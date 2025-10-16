# Implmentations

## multilevel feedback queue
process 進ready queue: `kernel/proc.c/pushintolist`判斷process位在哪個queue並放至對應的queue
```c
// general push into L1, L2, L3 queue
void
pushintolist(struct proc *p)
{
  struct proclistnode *pn;
  if((pn = allocproclistnode(p)) == 0) {
    panic("pushintolist: allocproclistnode");
  }
  if(p->priority <=49){
    pushbackproclist(&L3_queue, pn);
  }else if(p->priority <=99){
    pushsortedproclist(&L2_queue, pn);
    //pushsortedproclist(&L2_queue, pn);
  }else if(p->priority <=149){
    pushsortedproclist(&L1_queue, pn);
  }else panic("pushintolist: priority too large");
}

```

process 從ready轉為running: `kernel/proc.c/scheduler`從L1 queue開始檢查，若有則pop L1 queue, 若沒有則繼續檢查L2, L3, 若都沒有則繼續迴圈等待
```c
void
scheduler(void)
{
  struct proc *p;
  struct cpu *c = mycpu();

  initsortedproclist(&L1_queue, L1_cmp);
  initsortedproclist(&L2_queue, L2_cmp);
  
  c->proc = 0;
  for(;;){
    // Avoid deadlock by ensuring that devices can interrupt.
    intr_on();
    if((p = popL1_queue()) == 0){
      // no runnable process in L1, skip to L2
      if((p = popL2_queue()) == 0) {
        // no runnable process in L2, skip to L3
        if((p = popreadylist()) == 0) {
          // no runnable processes, waiting...
          continue;
        }
      }
    }
```

### L1 queue
使用`proc.h/struct sortedproclist`實作，搭配`proc.c/initsortedproclist, sizesortedproclist, pushsortedproclistpopsortedproclist`等等在proc.c定義好的function，每次push之後都能排序。排序的function則在`kernel/proc.c/L1_cmp`。
```c
// L1 queue compare function
int L1_cmp(struct proc *a, struct proc *b){
  int a_value = a->estibursttime - a->realbursttime;
  int b_value = b->estibursttime - b->realbursttime;
  if(a_value == b_value)return a->pid < b->pid;
  else return a_value < b_value;
}
```

### L2 queue
和L1 queue使用相同的`struct sortedproclist`

### L3 queue
使用`proc.h/proclist`實作，只是單純的FCFS，並沒有排序


## aging
每在ready queue待20個tick, 就要增加1 priority。使用`proc.h/struct proc/startreadyticks`來計算，在`proc.c/update_priority`實作。

```c
void update_priority(void){
  // L3 queue
  struct proclist *pl = &L3_queue;
  acquire(&pl->lock);
  struct proclistnode *pn1;
  for(pn1 = pl->head->next; pn1 != pl->tail; pn1 = pn1->next){
    struct proc *p = pn1->p;

    // case where this process is just running and maybe continue
    if(p->startreadyticks < p->startrunningticks)continue;

    //default value
    if(p->startreadyticks == 0)continue;

    int interval = (ticks - p->startreadyticks) / 20;
    p->priority = p->priority + interval;
    if(p->priority > 149)p->priority = 149;
    p->startreadyticks = p->startreadyticks + interval * 20;
```
`update_priority`會被`proc.c/scheduler`呼叫，是在每次process從running回到ready，context switch回到scheduler後呼叫。

## preempt

### preempt機制
在`proc.c/check_preempt`實作二件事:
1. 檢查當前cpu的process, myproc()，以及ready queue中優先級最高的process p。檢查p是否可以preempt。
2. 若可以被preempt，呼叫yield，將當前process myproc() 回到ready state。程式跳回scheduler，下一個schedule process p

```c
// check if highest priority process in reaady queue, can preempt current process
// only in some preempt case like fork, priorfork, wakeup will trigger this call
void
check_preempt(void)
{
  if(!myproc()){
    printf("NULL pointer to myproc()\n");
    return;
  }

  struct proc *p;

  // peek the highest priority process
  if(L1_queue.size > 0){
    p = L1_queue.head->next->p;
  }else if(L2_queue.size > 0){
    p = L2_queue.head->next->p;
  }else if(L3_queue.size > 0){
    p = L3_queue.head->next->p;
  }else return;// no process in ready queue

  // for debug
  if(mycpu()->noff != 0)return;

  // if myproc is L1
  if(myproc()->priority >= 100){
    if(p->priority>=100){
      // update myproc T, then compare
      myproc()->realbursttime = myproc()->realbursttime + ticks - myproc()->lastTticks;
      myproc()->lastTticks = ticks;
      if(L1_cmp(p, myproc())){
        printf("pid:%d/%d preempt(1) myproc:%d/%d ticks=%d\n", p->pid, p->priority,myproc()->pid, myproc()->priority,ticks);
        yield();
      }
    }
    以下省略...
```

### peempt時間點
進入ready queue的時候，就要呼叫`check_preempt`來確認。在`proc.c/fork, priorfork, wakeup, kill`都要。
實作上在這裡遇到一個問題，preempt是透過`proc.c/yield, proc.c/sched`來打斷當前process並重新schedule，而`sched`會比較此行:
```c
if(mycpu()->noff != 1)
    panic("sched locks");
```
不觸發panic並順利執行的條件，需要`mycpu()->noff`為1。這代表整個kernel中，只有一個lock是鎖著，就是當前process p的lock，其他lock都要釋放。因此在呼叫`check_preempt`的時間點，也要確保沒有任何鎖。

對於新增ready queue的不同system call，以下是實作:
- fork, priorfork
    在sys call結尾釋放所有lock後，再呼叫即可
    ```c
    pushintolist(np);
    release(&np->lock);
    check_preempt();

    return pid;
    ```
- kill
    檢查是否有從waiting中回到ready，若有，則在釋放lock後呼叫
    ```c
    release(&p->lock);
    if(wakeup)check_preempt();
    return 0;
    ```
- wakeup
    `proc.c/wakeup`是被`trap.c/clockintr`呼叫，並且在呼叫前有上鎖，因此不能在`wakeup`裡面呼叫`check_preempt`，需要到`clockintr`解除鎖後能呼叫:
    ```c
    void
    clockintr()
    {
      acquire(&tickslock);
      ticks++;
      wakeup(&ticks);
      release(&tickslock);
      check_preempt();
    }
    ```

### process變數使用時間點
- p->startreadyticks (for aging)
    - 在`proc.c/pushintolist`進入ready queue時，初始化為當下tick
    
    只有aging會使用，p->startreadyticks記錄進入ready queue的時間
    若更新priority後，將此時間往後移動
- p->startrunningticks (for L3 round robin)
    - 在`proc.c/scheduler`schedule時初始化為當下tick
    - 在`proc.c/implicityield`會檢查是否要round robin
- p->realbursttime, p->estibursttime, p->lastTticks (for L1 queue)
    - realbursttime是spec中提到，L1 queue使用的大T，estibursttime是小t，lastTticks是補充大T的計錄
    - 在`proc.c/fork` `priorfork`初始化T為0, t為0
    - 在`proc.c/scheduler`初始化lastTticks為ticks
    - 在`proc.c/yield`更新T
        ```c
        p->realbursttime = p->realbursttime + ticks - p->lastTticks;
        ```
    - 在`proc.c/sleep`先更新T，再用T算出t(i+1)項，再把T歸零:
        ```c
        p->realbursttime = p->realbursttime + ticks - p->lastTticks;
      p->estibursttime = (p->estibursttime + p->realbursttime) / 2;
      p->realbursttime = 0;
        ```
    - 在`proc.c/check_preempt`，若cpu的process，和ready queue最高優先級process都是L1 queue，那就會先將cpu的process更新T，而ti暫不更新。
    在一個cpu burst裡，可能會多次執行`check_preempt`並更新T，因此另外用lastTticks來記錄上次執行`check_preempt`時的tick。
        ```c
        myproc()->realbursttime = myproc()->realbursttime + ticks - myproc()->lastTticks;
        myproc()->lastTticks = ticks;
        if(L1_cmp(p, myproc())){
            printf("pid:%d/%d preempt(1) myproc:%d/%d ticks=%d\n", p->pid, p->priority,myproc()->pid, myproc()->priority,ticks);
            yield();
        }

        ```
    
    - `proc.c/L1_cmp`會使用t(i)-T的公式來判斷L1 queue的優先順序，push新process進L1 queue時會用到


