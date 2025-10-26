# Team Members & Contributions

 ### 1. **資工系碩一 114062545 左晁瑋**
 ### 2. **資工系碩一 114062594 吳嘉榮**

| 工作項目 | 分工 |
| -------- | -------- |
| Trace Code | 左晁瑋 & 吳嘉榮 |
| 功能實作 | 左晁瑋 & 吳嘉榮 |
| 文件撰寫 | 左晁瑋 & 吳嘉榮 |
| 功能測試 & Debug | 左晁瑋 & 吳嘉榮 |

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
int update_priority(void){
  // variable checking if priority is updated
  int change_queue = 0;

  // L1 queue
  struct sortedproclist *_l1_queue = &L1_queue;
  acquire(&_l1_queue->lock);
  struct proclistnode *pn1;
  for(pn1 = _l1_queue->head->next; pn1 != _l1_queue->tail; pn1 = pn1->next){
    struct proc *p = pn1->p;
    if(p->priority == 149)continue;

    // case where this process is just running and maybe continue
    if(p->startreadyticks < p->startrunningticks)continue;

    //default value
    if(p->startreadyticks == 0)continue;

    p->accreadyticks = p->accreadyticks + (ticks - p->startreadyticks);
    int interval = (p->accreadyticks - p->spentreadyticks) / 20;
    p->spentreadyticks = p->spentreadyticks + interval * 20;
    p->startreadyticks = p->startreadyticks + interval * 20;
    p->priority = p->priority + interval;
```
`update_priority`會在二個時機被呼叫:
1. 被`proc.c/scheduler`呼叫，是在每次process從running回到ready，context switch回到scheduler後呼叫。
2. 被`proc.c/implicityield`呼叫，每次timer interrupt會檢查

## preempt

### preempt機制
在`proc.c/check_preempt`實作:
1. 檢查當前cpu的process, myproc()，以及ready queue中優先級最高的process p。檢查p是否可以preempt
2. 分成myproc()是L1, L2, L3的三種情況判斷，每個情況下判斷: 
    - 若p在更高層的queue則preempt
    - 若p在同一層，L2 L3無法preempt, L1則呼叫函式比較優先級
    - 若p在更低層則不preempt
3. 若可以被preempt，呼叫yield，將當前process myproc() 切回到ready state。程式跳回scheduler，下一個schedule process p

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

### preempt時間點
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
在上述四個system call之外，aging增加priority後，若有將process移到更高層的queue，也會呼叫`check_preempt`

`proc.c/implicityield`
```c
if(update_priority() > 0)check_preempt();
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
    - realbursttime是spec中提到，L1 queue使用的大T，estibursttime是小t，lastTticks是補充大T的記錄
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
---
# Trace Code

## Timer Interrupt 機制

### 1. Setup Timer Interrupt: `timerinit` → `kernel/kernelvec.S:timervec`

#### kernel/start.c/timerinit()

這個函式在系統啟動時（machine mode）被呼叫，目的是配置硬體 timer interrupt。RISC-V 的架構中有規定 timer interrupt 必須在 machine mode 處理，這是因為 timer interrupt 需要直接操作硬體設備 CLINT (Core-Local Interruptor)。

**ln66-70: 設定第一次 timer interrupt 的觸發時間**
```c
int id = r_mhartid();
int interval = 10000;
*(uint64*)CLINT_MTIMECMP(id) = *(uint64*)CLINT_MTIME + interval;
```
每個 CPU core 都有自己的 CLINT，所以先用 `r_mhartid()` 取得當前 CPU 的 ID。CLINT 有兩個重要的 register：
- `CLINT_MTIME`: 一個不斷遞增的計數器（hardware counter）
- `CLINT_MTIMECMP`: 一個比較數值，當 MTIME >= MTIMECMP 時就會產生 interrupt

這裡把 MTIMECMP 設為 (當前 MTIME + 10000)，所以大約 10000 個 cycle 後（在 QEMU 中約 1/10 秒）就會產生第一次 interrupt。

**ln76-79: 準備 scratch 記憶體區域**
```c
uint64 *scratch = &timer_scratch[id][0];
scratch[3] = CLINT_MTIMECMP(id);
scratch[4] = interval;
w_mscratch((uint64)scratch);
```
需要 scratch 區域是因為 machine mode 的 interrupt handler（timervec）是用組語寫的，不能直接存取 C 的全域變數。所以我們把必要的資訊（CLINT register 位址、interval 值）放在一個固定的記憶體位置，然後把這個位置的指標存到 `mscratch` register。

scratch array 的佈局：
- `scratch[0..2]`: 空間給 timervec 暫時保存 register（a1, a2, a3）
- `scratch[3]`: CLINT_MTIMECMP register 的位址
- `scratch[4]`: interval 值（10000）

**ln82: 設定 machine-mode trap handler**
```c
w_mtvec((uint64)timervec);
```
`mtvec` (machine trap vector) register 決定了 machine mode 的 interrupt/exception 會跳到哪裡執行。我們把它設為 timervec 的位址，這樣 timer interrupt 發生時，硬體就會跳到 timervec 開始執行。

**ln85-88: 啟用 timer interrupt**
```c
w_mstatus(r_mstatus() | MSTATUS_MIE);
w_mie(r_mie() | MIE_MTIE);
```
RISC-V 的 interrupt 有兩層開關：
1. `mstatus.MIE`: 全域的 machine-mode interrupt enable
2. `mie.MTIE`: 專門控制 timer interrupt 的開關

p.s. 兩個都要打開，timer interrupt 才會真的發生。

---

#### kernel/kernelvec.S/timervec

當 CLINT 偵測到 MTIME >= MTIMECMP，硬體會自動執行以下動作：
1. 把當前的 privilege mode 存到 `mstatus.MPP`
2. 把 interrupt enable bit 清除（`mstatus.MIE = 0`）
3. 把當前的 PC 存到 `mepc` register
4. 把 PC 設為 `mtvec` 的值（也就是跳到 timervec）

**ln101: 取得 scratch 區域指標**
```assembly
csrrw a0, mscratch, a0
```
這個指令做兩件事（atomic operation）：
1. 把 a0 的值存到 mscratch
2. 把 mscratch 的舊值讀到 a0

p.s. 簡單來說就是 swap

執行後，a0 就指向我們在 timerinit 準備的 scratch 了，而原本的 a0 值被暫時存到 mscratch。

**ln102-104: 保存會用到的 register**
```assembly
sd a1, 0(a0)
sd a2, 8(a0)
sd a3, 16(a0)
```

**ln108-112: 設定下一次 timer interrupt**
```assembly
ld a1, 24(a0)     # a1 = scratch[3] = CLINT_MTIMECMP(id) 的位址
ld a2, 32(a0)     # a2 = scratch[4] = interval = 10000
ld a3, 0(a1)      # a3 = *CLINT_MTIMECMP (讀取當前的比較值)
add a3, a3, a2    # a3 = a3 + interval (加上 10000)
sd a3, 0(a1)      # *CLINT_MTIMECMP = a3 (寫回新的比較值)
```
這邊的核心邏輯是：`*CLINT_MTIMECMP += interval`。要馬上設定下一次是因為如果不設，CLINT 會一直觸發 interrupt（因為 MTIME 已經 >= MTIMECMP 了）。透過把 MTIMECMP 加上 interval，我們確保下一次 interrupt 會在大約 10000 cycles 後發生。

**ln116-117: 觸發 software interrupt**
```assembly
li a1, 2
csrw sip, a1
```
此為最關鍵的步驟：`sip` (supervisor interrupt pending) register 的 bit 1（值為 2）是 SSIP (supervisor software interrupt pending)。透過設定這個 bit，我們觸發了一個 software interrupt。

為什麼要這樣做？因為 machine mode 有很多限制：
- 沒有 virtual memory（paging 機制關閉）
- 不能存取 kernel 的資料結構（因為沒有 paging）
- Control register 跟 supervisor mode 完全不同

所以 timervec 只能做最基本的工作（保存 register、設定下次中斷），然後馬上把控制權轉交給 supervisor mode。Software interrupt 會讓 CPU 在返回到被中斷的 code 後，立刻觸發一個 supervisor-mode 的 interrupt，這樣我們就可以在 supervisor mode 執行複雜的邏輯（更新 ticks、呼叫 scheduler 之類的）。

**ln119-122: 恢復 register**
```assembly
ld a3, 16(a0)
ld a2, 8(a0)
ld a1, 0(a0)
csrrw a0, mscratch, a0
```
從 scratch array 恢復 a1, a2, a3，然後再次執行 `csrrw` 把原本的 a0 值從 mscratch 拿回來。

**ln124: 返回**
```assembly
mret
```
`mret` (machine return) 指令會：
1. 把 privilege mode 恢復成 `mstatus.MPP` 的值（回到 supervisor mode 或 user mode）
2. 把 PC 恢復成 `mepc` 的值（回到被中斷的 code）
3. 把 `mstatus.MIE` 恢復（重新啟用 interrupt）

但因為我們剛才設定了 SSIP bit，所以在執行幾條指令後，CPU 會立刻觸發 software interrupt，跳到 supervisor mode 的 trap handler。

---

### 2. User Space Interrupt Handler: `usertrapret` → `trampoline.S:uservec` → `usertrap` → `devintr` → `clockintr`

以上這個 handing 順序處理的是：當 process 在 user space 執行時，software interrupt 發生了，要怎麼進入 kernel 處理。

#### kernel/trap.c/usertrapret()

這個函式的呼叫時機是：當 kernel 要返回 user space 時（例如: system call 結束、trap 處理完畢等）。它的目的是設定好環境，讓之後從 user space 來的 trap 可以正確處理。

**ln97: 關閉 interrupt**
```c
intr_off();
```
接下來要修改一些重要的 register（stvec, sstatus, sepc），在這期間不能被 interrupt 打斷，所以先關閉 interrupt。

**ln100-101: 設定 user space 的 trap handler**
```c
uint64 trampoline_uservec = TRAMPOLINE + (uservec - trampoline);
w_stvec(trampoline_uservec);
```
`stvec` (supervisor trap vector) register 決定了 supervisor mode 的 trap 會跳到哪裡。這裡把它設為 uservec 的位址。

為什麼要用 `TRAMPOLINE + (uservec - trampoline)` 這種寫法？因為 trampoline 這一頁的 code 在 user page table 和 kernel page table 中都有 mapping，而且都是在 `TRAMPOLINE` 這個固定的虛擬位址。`(uservec - trampoline)` 計算的是 uservec 在 trampoline page 中的 offset，加上 TRAMPOLINE 就得到 uservec 的虛擬位址。

**ln105-108: 設定 trapframe**
```c
p->trapframe->kernel_satp = r_satp();
p->trapframe->kernel_sp = p->kstack + PGSIZE;
p->trapframe->kernel_trap = (uint64)usertrap;
p->trapframe->kernel_hartid = r_tp();
```
Trapframe 是一個 page，每個 process 都有一個，用來保存 user register 和一些 kernel 資訊。這裡設定的是：
- `kernel_satp`: kernel page table 的 register 值
- `kernel_sp`: 這個 process 的 kernel stack pointer（指向 stack 的頂端）
- `kernel_trap`: usertrap 函式的位址
- `kernel_hartid`: CPU ID（存在 tp register）

要存到 trapframe 是因為等一下 uservec 會需要這些資訊來切換到 kernel 環境，但 uservec 是在 user page table 的環境下執行的，不能直接存取 kernel 的全域變數。而 Trapframe 在 user page table 和 kernel page table 中都有 mapping（在 TRAPFRAME 這個固定的虛擬位址），所以 uservec 可以透過 trapframe 取得這些資訊。

p.s. 同理當初 mp1 做 ecall 從 uservec 到 usertrap 的場景

**ln114-117: 設定返回 user mode 的狀態**
```c
unsigned long x = r_sstatus();
x &= ~SSTATUS_SPP;
x |= SSTATUS_SPIE;
w_sstatus(x);
```
`sstatus` register 控制 supervisor mode 的狀態。這裡修改兩個 bit：
- `SPP` (supervisor previous privilege): 清除成 0，代表之前是 user mode。這樣等一下執行 `sret` 時，就會返回 user mode
- `SPIE` (supervisor previous interrupt enable): 設為 1，代表返回 user mode 後要啟用 interrupt

**ln120: 設定返回的 PC**
```c
w_sepc(p->trapframe->epc);
```
`sepc` (supervisor exception program counter) 是 `sret` 指令會跳到的位址。我們把它設為 trapframe 裡保存的 user PC，這樣 process 就會從上次被中斷的地方繼續執行。

**ln128-129: 跳到 trampoline 的 userret (function pointer call)**
```c
uint64 trampoline_userret = TRAMPOLINE + (userret - trampoline);
((void (*)(uint64))trampoline_userret)(satp);
```
把 user page table 的 satp 值當作參數傳過去、restore regiesters、並用 sret 返回 user mode。

---

#### kernel/trampoline.S/uservec

如今現在假設 process 在 user space 執行，然後 software interrupt（由 timervec 觸發的）發生了。硬體會自動開始做：
1. 把 privilege mode 切到 supervisor mode
2. 把 interrupt enable 關閉
3. 把當前 PC 存到 `sepc`
4. 把 `scause` 設為 interrupt 的原因（software interrupt 是 0x8000000000000001L）
5. 把 PC 設為 `stvec`（也就是跳到 uservec）

p.s. 這時候 CPU 是在 supervisor mode，但還在使用 user page table，所以 uservec 不能直接存取 kernel 的資料結構，只能透過 trapframe（在 user 和 kernel page table 都有 mapping）。

**ln31: 保存 user 的 a0 (用 a0 作為 trapframe 的指標)**
```assembly
csrw sscratch, a0
```
**ln36: 載入 trapframe 位址**
```assembly
li a0, TRAPFRAME
```
TRAPFRAME 是一個固定的虛擬位址，在 user 和 kernel page table 中都指向這個 process 的 trapframe page。

**ln39-68: 保存所有 user register**
```assembly
sd ra, 40(a0)
sd sp, 48(a0)
sd gp, 56(a0)
sd tp, 64(a0)
# ... 
```
把 user 的所有 register（除了 a0）都存到 trapframe。因為接下來要執行 kernel code，會用到這些 register，所以要先把 user 的值存起來，等返回 user space 時再恢復。

**ln71-72: 保存 user 的 a0**
```assembly
csrr t0, sscratch
sd t0, 112(a0)
```
從 sscratch 取回 user 的 a0，存到 trapframe。

**ln75: 載入 kernel stack pointer**
```assembly
ld sp, 8(a0)
```
從 `trapframe->kernel_sp` 載入這個 process 的 kernel stack pointer。每個 process 都有自己的 kernel stack，用來執行 kernel code。

**ln78: 載入 CPU ID**
```assembly
ld tp, 32(a0)
```
從 `trapframe->kernel_hartid` 載入 CPU ID 到 tp register。Kernel code 會用 tp 來判斷當前在哪個 CPU 執行。

**ln81: 載入 usertrap 的位址**
```assembly
ld t0, 16(a0)
```
從 `trapframe->kernel_trap` 載入 usertrap 函式的位址到 t0。

**ln85-95: 切換到 kernel page table**
```assembly
ld t1, 0(a0)
sfence.vma zero, zero
csrw satp, t1
sfence.vma zero, zero
```
最關鍵的來了：從 `trapframe->kernel_satp` 載入 kernel page table 的值，然後寫到 `satp` register，完成 page table 的切換。

`sfence.vma` 用來 flush TLB。TLB 是 page table 的 cache，切換 page table 後要 flush TLB，確保之後的 memory access 會使用新的 page table。

- 第一次是在切換 page table 前，確保所有之前的 memory operation 都完成了。
- 第二次是在切換後，確保之後的 memory operation 會使用新的 page table。

**ln98: 跳到 usertrap**
```assembly
jr t0
```
`jr` 指令跳到 t0 的值（usertrap 的位址）。從此，我們就已經確定在 kernel space 執行 C code 了。

---

#### kernel/trap.c/usertrap()

Usertrap 是從 user space 來的 trap 的統一入口點，處理 system call、interrupt、exception 等各種情況。

**ln41-42: 檢查是否從 user mode 來的**
```c
if((r_sstatus() & SSTATUS_SPP) != 0)
  panic("usertrap: not from user mode");
```
`sstatus.SPP` bit 記錄了 trap 發生前的 privilege mode。0 代表 user mode，1 代表 supervisor mode。如果不是 0，代表有 bug（例如: 從 kernel mode 跳到 uservec）。

**ln46: 設定 kernel 的 trap handler**
```c
w_stvec((uint64)kernelvec);
```
現在已經在 kernel 了，所以把 stvec 改成 kernelvec。這樣如果在 kernel 執行期間又發生 interrupt（例如: 又來一個 timer interrupt），就會走 kernelvec → kerneltrap 的路徑，而不是 uservec → usertrap。

**ln48-51: 取得 process 和保存 PC**
```c
struct proc *p = myproc();
p->trapframe->epc = r_sepc();
```
`myproc()` 根據當前 CPU 的 `c->proc` 取得當前執行的 process。

把 `sepc` 的值（user 的 PC）存到 trapframe，這樣等返回 user space 時才知道要從哪裡繼續執行。

**ln53-74: 根據 trap 的原因分類處理**
```c
if(r_scause() == 8){
  // system call
  if(killed(p))
    exit(-1);
  p->trapframe->epc += 4;
  intr_on();
  syscall();
} else if((which_dev = devintr()) != 0){
  // device interrupt
} else {
  // exception
  printf("usertrap(): unexpected scause %p pid=%d\n", r_scause(), p->pid);
  setkilled(p);
}
```
`scause` (supervisor cause) register 記錄了 trap 的原因：
- `8`: ecall from user mode（system call）
- 其他：可能是 interrupt 或 exception

對於 system call，要特別處理：
1. 檢查 process 是否被 killed
2. 把 trapframe->epc 加 4，因為 ecall 是 4 bytes，我們要返回到 ecall 的下一條指令
3. 呼叫 `intr_on()` 啟用 interrupt（system call 執行期間可以被 interrupt）
4. 呼叫 `syscall()` 執行實際的 system call (mp1 實作過)

對於 interrupt，呼叫 `devintr()` 判斷是哪種 device interrupt。

**ln80-81: 處理 timer interrupt**
```c
if(which_dev == 2)
  implicityield();
```
`devintr()` 返回 2 代表是 timer interrupt（也就是我們從 timervec 觸發的 software interrupt）。呼叫 `implicityield()` 來判斷是否要讓 process 讓出 CPU。

**ln83: 返回 user space**
```c
usertrapret();
```
Trap 處理完畢，呼叫 `usertrapret()` 返回 user space（也就是前面講的那個函式，會設定好環境然後跳到 userret）。

---

#### kernel/trap.c/devintr()

Devintr 的目的是判斷 interrupt 的類型，並呼叫對應的 handler。

**ln181: 讀取 scause**
```c
uint64 scause = r_scause();
```

**ln183-204: External interrupt (透過 PLIC)**
```c
if((scause & 0x8000000000000000L) && (scause & 0xff) == 9){
  int irq = plic_claim();
  
  if(irq == UART0_IRQ){
    uartintr();
  } else if(irq == VIRTIO0_IRQ){
    virtio_disk_intr();
  }
  
  if(irq)
    plic_complete(irq);
  
  return 1;
}
```
`scause` 的最高 bit 是 1 代表是 interrupt（不是 exception）。低 8 bits 是 9 代表是 external interrupt。

External interrupt 是透過 PLIC (platform-level interrupt controller) 來的。呼叫 `plic_claim()` 取得是哪個裝置的 interrupt，然後呼叫對應的 handler。

**ln205-221: Software interrupt (timer)**
```c
else if(scause == 0x8000000000000001L){
  if(cpuid() == 0){
    clockintr();
  }
  
  w_sip(r_sip() & ~2);
  
  return 2;
}
```
`scause == 0x8000000000000001L` 代表是 software interrupt，也就是 timervec 觸發的那個。

xv6 只用一個全域的 ticks 計數器（絕對時間），用一個 CPU (`cpuid() == 0`) 來更新 `clockintr()` 。其他 CPU 的 timer interrupt 只是用來觸發 scheduling，不需要更新 ticks。

`w_sip(r_sip() & ~2)` 清除 `sip.SSIP` bit，acknowledge 這個 software interrupt。如果不清除，interrupt 會一直 pending。

返回 2 代表這是 timer interrupt，讓 usertrap 知道要呼叫 `implicityield()`！

---

#### kernel/trap.c/clockintr()

Clockintr 只做三件事：ticks、wakeup(&ticks) 、check_preempt() 。

**ln166-170: 更新 ticks 和喚醒等待的 process**
```c
acquire(&tickslock);
ticks++;
wakeup(&ticks);
release(&tickslock);
check_preempt();
```
`ticks` 是一個全域變數，記錄系統啟動後經過了幾個 timer interrupt。每次 timer interrupt 就加 1。

`wakeup(&ticks)` 會喚醒所有在 `&ticks` 這個 channel 上睡眠的 process。例如: `sleep` system call 會讓 process 在 `&ticks` 上睡眠，等 ticks 增加到某個值後，`clockintr` 的 `wakeup` 就會喚醒它們。

`check_preempt()` 會判斷是否要立刻搶占。


p.s. 由於 `ticks` 是 global variable，可能有多個 CPU 同時存取（一個 CPU 在 clockintr 增加 ticks，另一個 CPU 在 sys_sleep 讀取 ticks）。`tickslock` 確保同時只有一個 CPU 可以存取 ticks。

---

### 3. Kernel Space Interrupt Handler: `usertrap` → `kernelvec` → `kerneltrap` → `devintr` → `clockintr`

以上這個 handing 順序處理的是：當 kernel 自己在執行 code 時，software interrupt 發生了，要怎麼處理。

#### kernel/kernelvec.S/kernelvec

假設 kernel 正在執行某個 function，然後 software interrupt 發生了。跟 user space 的情況類似，硬體會自動跳到 `stvec` 的值。但這次 `stvec` 是 kernelvec。那與 uservec 的最大差別是這次已經在 kernel page table 了，所以不需要切換 page table。

**ln14: 在 stack 上分配空間**
```assembly
addi sp, sp, -256
```
直接在當前的 kernel stack 上分配 256 bytes 來保存 register。不需要像 uservec 那樣用 trapframe，因為我們已經在 kernel 了，可直接用 stack，沒問題的。

**ln17-47: 保存所有 register**
```assembly
sd ra, 0(sp)
sd sp, 8(sp)
sd gp, 16(sp)
# ... (保存所有 register)
```
由於我們不知道被中斷的 kernel code 正在用哪些 register，為了安全起見把所有 register 都存到 stack 上。

**ln50: 呼叫 kerneltrap**
```assembly
call kerneltrap
```
跳到 kerneltrap 去處理 interrupt。

**ln53-83: 恢復 register**
```assembly
ld ra, 0(sp)
ld sp, 8(sp)
ld gp, 16(sp)
# ... (恢復大部分 register，沒恢復 tp)
```

**ln85-88: 恢復 stack 和返回**
```assembly
addi sp, sp, 256
sret
```
釋放 stack 上的空間，然後 `sret` 返回到被中斷的 kernel code。

---

#### kernel/trap.c/kerneltrap()

Kerneltrap 處理 kernel space 的 interrupt 和 exception。

**ln138-140: 保存 trap register**
```c
uint64 sepc = r_sepc();
uint64 sstatus = r_sstatus();
uint64 scause = r_scause();
```
會需要保存是因為接下來可能會發生 context switch（呼叫 yield），會改變這些 register 的值。等返回時要恢復，才能正確返回到被中斷的 code。

**ln142-145: 檢查是否從 supervisor mode 來的**
```c
if((sstatus & SSTATUS_SPP) == 0)
  panic("kerneltrap: not from supervisor mode");
if(intr_get() != 0)
  panic("kerneltrap: interrupts enabled");
```
`sstatus.SPP` 應該是 1（代表從 supervisor mode 來的）。Interrupt 應該是關閉的（因為我們在處理 interrupt）。

**ln147-150: 判斷 interrupt 類型**
```c
if((which_dev = devintr()) == 0){
  printf("scause %p\n", scause);
  printf("sepc=%p stval=%p\n", r_sepc(), r_stval());
  panic("kerneltrap");
}
```
呼叫 `devintr()` 判斷。如果返回 0 代表不是 device interrupt，而是 exception（錯誤），就 panic。

**ln154-155: 處理 timer interrupt**
```c
if(which_dev == 2 && myproc() != 0 && myproc()->state == RUNNING)
  implicityield();
```
如果是 timer interrupt，而且當前有 process 在執行（不是 scheduler），就呼叫 `implicityield()`。

**ln163-164: 恢復 trap register**
```c
w_sepc(sepc);
w_sstatus(sstatus);
```
恢復一開始保存的 trap register，然後返回到 kernelvec，kernelvec 會恢復其他 register 並執行 sret。

之後一樣是呼叫 `devintr()` → `clockintr()` 的流程，跟 user space 的情況完全相同。

---

## Process State Mapping

### kernel/proc.h/enum procstate ln82

```c
enum procstate { UNUSED, USED, SLEEPING, RUNNABLE, RUNNING, ZOMBIE };
```

這六個狀態對應到課程講義的五個狀態（New, Ready, Running, Waiting, Terminated）：

**UNUSED**
- 意義：proc table 的這個 entry 是空的，沒有被任何 process 使用
- 不對應課程中介紹過的任何狀態，因為它不是一個真正的 process

**USED → New**
- 意義：process 剛被 `allocproc()` 分配，正在初始化
- 對應課程中介紹過的 "New" 狀態

**RUNNABLE → Ready**
- 意義：process 已經準備好執行，正在某個 ready queue 等待 scheduler 選擇
- 對應課程中介紹過的 "Ready" 狀態

**RUNNING → Running**
- 意義：process 正在某個 CPU 上執行
- 對應課程中介紹過的 "Running" 狀態

**SLEEPING → Waiting**
- 意義：process 在等待某個事件發生（I/O 完成、timer、其他 process 的動作等）
- 對應課程中介紹過的 "Waiting" 狀態

**ZOMBIE → Terminated**
- 意義：process 已經執行完畢，但還沒被 parent 回收
- 對應課程中介紹過的 "Terminated" 狀態

---

## Process State Transitions

### 1-1. New → Ready: `userinit` → `allocproc` → `pushintolist`

#### kernel/proc.c/userinit()

Userinit 在系統啟動時被 main() 呼叫，創建第一個 user process。

**ln250: 分配 process**
```c
p = allocproc();
```
呼叫 allocproc() 取得一個新的 process 結構。這時候 p->state = USED (aka New)。

**ln251: 設為 initproc**
```c
initproc = p;
```
將新創建的 process 設為系統的 init process。

**ln255-256: 載入 initcode**
```c
uvmfirst(p->pagetable, initcode, sizeof(initcode));
p->sz = PGSIZE;
```
`uvmfirst()` 分配一個 physical page，把 initcode 的內容複製進去，然後在 process 的 page table 中建立 mapping（virtual address 0 → 這個 physical page）。

`p->sz` 是 process 的 memory size，設為 PGSIZE (4096 bytes)。

**ln259-260: 設定 trapframe**
```c
p->trapframe->epc = 0;
p->trapframe->sp = PGSIZE;
```
Trapframe 存的是 user register。`epc` 是 user 的 PC，設為 0 代表從 address 0 開始執行（也就是 initcode 的第一條指令）。

`sp` (stack pointer) 設為 PGSIZE，代表 user stack 從 page 的最高位址往下長。


**ln265-267: 轉換到 Ready 狀態**
```c
p->state = RUNNABLE;
procstatelog(p);
pushintolist(p);
```
把 state 改成 RUNNABLE，然後呼叫 `pushintolist()` 把 process 加到 ready queue。這裡完成了 New → Ready 的轉換。

---

#### kernel/proc.c/allocproc()

Allocproc 的核心工作是：在 proc table 中找一個 UNUSED 的 entry，分配資源，初始化成 USED 狀態。

**ln127-135: 在 proc table 尋找 UNUSED entry**
```c
for(p = proc; p < &proc[NPROC]; p++) {
  acquire(&p->lock);
  if(p->state == UNUSED) {
    goto found;
  } else {
    release(&p->lock);
  }
}
return 0;
```
`proc` 是一個 global array，包含 NPROC (64) 個 proc 結構。Loop 找第一個 state == UNUSED 的，找到後持有它的 lock 並跳到 found。

p.s. 需要持有 lock 是因為可能有多個 CPU 同時在跑 allocproc，要確保同一個 proc entry 不會被分配給兩個 process。

**ln138-139: 分配 pid 和設為 USED**
```c
p->pid = allocpid();
p->state = USED;
```
`allocpid()` 從 global counter `nextpid` 分配一個唯一的 pid，然後加 1。

設為 USED 代表這個 process 正在初始化 (還無法執行)。

**ln142-146: 分配 trapframe**
```c
if((p->trapframe = (struct trapframe *)kalloc()) == 0){
  freeproc(p);
  release(&p->lock);
  return 0;
}
```
`kalloc()` 分配一個 physical page 給 trapframe。如果分配失敗（memory 不夠），呼叫 `freeproc()` 清理，然後返回 0 (失敗)。

**ln149-154: 建立 page table**
```c
p->pagetable = proc_pagetable(p);
if(p->pagetable == 0){
  freeproc(p);
  release(&p->lock);
  return 0;
}
```
`proc_pagetable()` 建立一個空的 user page table，並 map trampoline 和 trapframe 這兩個特殊的 page。如果失敗就清理並返回。

**ln158-160: 設定 context**
```c
memset(&p->context, 0, sizeof(p->context));
p->context.ra = (uint64)forkret;
p->context.sp = p->kstack + PGSIZE;
```
Context 存的是 kernel 的 register，用於 context switch。這裡設定：
- `ra` = forkret 的位址
- `sp` = kernel stack 的頂端

p.s. 為什麼 ra 要設為 forkret？因為當 scheduler 第一次 schedule 這個 process 時，會執行 `swtch(&c->context, &p->context)`，這會載入 p->context 的 register，然後 `ret` 到 ra，也就是跳到 forkret。Forkret 是新 process 的第一個 kernel function，它會釋放 lock 然後跳到 usertrapret，最後返回 user space。

---

#### kernel/proc.c/pushintolist() 

Pushintolist 是根據 process 的 priority 決定要加到哪個 ready queue。

**ln1231-1234: 分配 proclistnode**
```c
struct proclistnode *pn;
if((pn = allocproclistnode(p)) == 0) {
  panic("pushintolist: allocproclistnode");
}
```
Ready queue 是用 linked list 實作的，每個 node 是一個 proclistnode，裡面有指向 process 的 pointer、prev 和 next pointer。

`allocproclistnode()` 從一個 global array 中找一個 unused 的 node，設定它的 `p` pointer，然後返回。

**ln1237: 記錄進入 ready queue 的時間**
```c
p->startreadyticks = ticks;
```
這個 time stamp 用於 aging 機制。系統會定期檢查 process 在 ready queue 等了多久，等太久就增加 priority，避免 starvation。

**ln1239-1246: 根據 priority 加入對應的 queue**
```c
if(p->priority <=49){
  pushbackproclist(&L3_queue, pn);
}else if(p->priority <=99){
  pushsortedproclist(&L2_queue, pn);
}else if(p->priority <=149){
  pushsortedproclist(&L1_queue, pn);
}else panic("pushintolist: priority too large");
```
- **L3 (priority 0-49)**: RR 排班，FIFO queue，用 `pushbackproclist` 加到尾端
- **L2 (priority 50-99)**: Non-preemptive priority scheduling，sorted list，用 `pushsortedproclist` 依 priority 排序插入
- **L1 (priority 100-149)**: Preemptive SJF，sorted list，用 `pushsortedproclist` 依剩餘時間排序插入


---

### 1-2. New → Ready: `fork` → `allocproc` → `pushintolist`

#### kernel/proc.c/fork()

Fork 是 parent process 創建 child process 的 system call。Child 會繼承 parent 的 memory、open files、cwd 等，但有自己的 pid。

**ln302-304: 分配 process**
```c
if((np = allocproc()) == 0){
  return -1;
}
```
呼叫 allocproc() 取得新 process。如果失敗（沒有可用的 proc entry 或 memory 不夠）就返回 -1。

**ln306-312: 初始化 scheduling 相關變數**
```c
np->priority = 149;
np->statelogenabled = 0;
np->estibursttime = 0;
np->realbursttime = 0;
np->accreadyticks = 0;
np->spentreadyticks = 0;
```
這些變數用於 scheduling：
- `priority`: 初始設為 149 (L1 最高優先權)
- `estibursttime`: 估計的 CPU burst time，用於 L1 的 SJF
- `realbursttime`: 當前 burst 已執行的時間
- `accreadyticks`: 累積的等待時間（用於 aging）
- `spentreadyticks`: 已經「用掉」的等待時間（轉換成 priority 增加的部分）

**ln315-320: 複製 parent 的 memory**
```c
if(uvmcopy(p->pagetable, np->pagetable, p->sz) < 0){
  freeproc(np);
  release(&np->lock);
  return -1;
}
np->sz = p->sz;
```
`uvmcopy()` 把 parent 的所有 user pages 複製到 child 的 page table。

**ln323: 複製 trapframe**
```c
*(np->trapframe) = *(p->trapframe);
```
把 parent 的所有 user register 複製到 child。這樣 child 返回 user space 時，會從跟 parent 相同的地方繼續執行，看到相同的 register 值。

**ln326: 設定 fork 的返回值**
```c
np->trapframe->a0 = 0;
```
p.s. a0 register 是 function 的返回值：Parent 的 fork 會返回 child 的 pid，而 child 的 fork 返回 0。透過檢查 fork 的返回值，process 就知道自己是 parent 還是 child。

**ln329-332: 複製 open files**
```c
for(i = 0; i < NOFILE; i++)
  if(p->ofile[i])
    np->ofile[i] = filedup(p->ofile[i]);
np->cwd = idup(p->cwd);
```
複製所有 open file descriptors 和 current directory。

**ln334: 複製 process name**
```c
safestrcpy(np->name, p->name, sizeof(p->name));
```

**ln336: 記錄 pid**
```c
pid = np->pid;
```

**ln338-342: 設定 parent pointer**
```c
release(&np->lock);
acquire(&wait_lock);
np->parent = p;
release(&wait_lock);
```
設定 child 的 parent pointer。需要 wait_lock 因為這個 pointer 會被 wait() 和 exit() 存取。

**ln344-349: 轉換到 Ready 狀態**
```c
acquire(&np->lock);
procstatelog(np);
np->state = RUNNABLE;
procstatelog(np);
pushintolist(np);
release(&np->lock);
```
設為 RUNNABLE 並加入 ready queue，完成 New → Ready 轉換。記錄 state change 兩次：一次是 initial state，一次是 RUNNABLE。

**ln350: 檢查是否要搶占 (preemption 實作)**
```c
check_preempt();
```
檢查新創建的 process 是否應該立即搶占當前執行的 process。

---
### 1-3. New → Ready: `priorfork` → `allocproc` → `pushintolist`

#### kernel/proc.c/priorfork()

Priorfork 是 fork 的變體，允許指定 priority 和是否啟用 state logging。

**ln364-366: 分配 process**
```c
if((np = allocproc()) == 0){
  return -1;
}
```

**ln368-373: 初始化 scheduling 相關變數**
```c
np->priority = priority;
np->statelogenabled = statelogenabled;
np->estibursttime = 0;
np->realbursttime = 0;
np->accreadyticks = 0;
np->spentreadyticks = 0;
```
與 fork 不同的是，這裡 priority 和 statelogenabled 是由參數指定的，不是固定值。但後續其他步驟與 fork 相同。

---

### 2. Running → Ready: `kerneltrap`, `usertrap` → `implicityield` → `yield` → `pushintolist` → `sched` → `swtch`

Timer interrupt 發生後，經過 usertrap/kerneltrap → devintr → clockintr，然後在 usertrap/kerneltrap 中透過 implicityield 檢查是否要 yield。

#### kernel/trap.c/usertrap() & kerneltrap()

當 timer interrupt 發生時，會經過以下路徑：
- **User space**: `timervec` → `uservec` → `usertrap()` → `devintr()` → `clockintr()`
- **Kernel space**: `timervec` → `kernelvec` → `kerneltrap()` → `devintr()` → `clockintr()`

這些函數的詳細實作已在 Timer Interrupt 機制說明過，這裡只關注與狀態轉換相關的部分：

**關鍵點**：
- `devintr()` 返回 2 代表 timer interrupt
- 在 `usertrap()` (ln81) 和 `kerneltrap()` (ln155) 中會檢查：如果是 timer interrupt 就呼叫 `implicityield()`
- `clockintr()` (ln164-171) 會：
  1. 增加 ticks counter
  2. 喚醒在 &ticks 上睡眠的 process
  3. 呼叫 `check_preempt()` 檢查是否要立即搶占

---

#### kernel/proc.c/implicityield()

(詳細實作已在 Timer Interrupt 機制說明過了)

**重點概念**：
```c
struct proc *p = myproc();
if(ticks - p->startrunningticks >= 10 && p->priority<=49) {
  yield();
}
```
L3 process (priority <= 49) 每執行 10 ticks 就 yield，實現 Round-Robin scheduling。L1 和 L2 不受 time slice 限制，由搶占機制控制。

---

#### kernel/proc.c/yield()

Yield 是 process 主動讓出 CPU 的 function，也可以被 implicityield 呼叫。

**ln629-630: 獲取 lock**
```c
struct proc *p = myproc();
acquire(&p->lock);
```
需要持有 lock 才能修改 p->state。

**ln631: 轉換到 Ready 狀態**
```c
p->state = RUNNABLE;
```

**ln633: 更新 realbursttime**
```c
p->realbursttime = p->realbursttime + ticks - p->lastTticks;
```
計算這次 burst 執行的時間，累加到 realbursttime。這用於 L1 的 SJF scheduling。

**ln635-636: 加入 ready queue**
```c
procstatelog(p);
pushintolist(p);
```
記錄 state change，然後加回 ready queue。

**ln637: Context switch**
```c
sched();
```
呼叫 sched() 切換到 scheduler。

**ln639: 釋放 lock**
```c
release(&p->lock);
```
注意 lock 的釋放是在 sched() 返回之後，也就是下次這個 process 被 schedule 回來之後。

---

#### kernel/proc.c/sched()

Sched 是 process 切換到 scheduler 的 function。它做一些檢查，然後呼叫 swtch。

**ln611-618: 檢查條件**
```c
if(!holding(&p->lock))
  panic("sched p->lock");
if(mycpu()->noff != 1)
  panic("sched locks");
if(p->state == RUNNING)
  panic("sched running");
if(intr_get())
  panic("sched interruptible");
```
這些檢查確保 sched 在正確的狀態下被呼叫：
- 必須持有 p->lock（保護 p->state）
- 不能持有其他 lock（`mycpu()->noff` 應是 1）
- p->state 不能是 RUNNING（應該已經改成 RUNNABLE/SLEEPING/ZOMBIE）
- Interrupt 應該是關閉的（因為持有 lock）

**ln620-622: Context switch**
```c
intena = mycpu()->intena;
swtch(&p->context, &mycpu()->context);
mycpu()->intena = intena;
```
保存 intena（最外層 lock 之前的 interrupt enable 狀態），呼叫 swtch 切換到 scheduler，返回後恢復 intena。

---

#### kernel/switch.S/swtch

Swtch 是用 assembly 寫的，因為需要直接操作 register。

```assembly
swtch:
    # Save old context
    sd ra, 0(a0)
    sd sp, 8(a0)
    sd s0, 16(a0)
    # ... 
    
    # Load new context
    ld ra, 0(a1)
    ld sp, 8(a1)
    ld s0, 16(a1)
    # ... 
    
    ret
```

**ln10-23: 保存 old context**
RISC-V calling convention 規定，callee-saved registers (s0-s11, ra, sp) 由 called function 保存。我們把這些 register 存到 a0 指向的 context (也就是 p->context)。

Caller-saved registers (t0-t6, a0-a7) 已經由 calling function (sched) 保存在 stack 上了。C compiler 會自動產生 code 在 function call 前後保存/恢復 caller-saved registers。

**ln25-38: 載入 new context**
從 a1 指向的 context (mycpu()->context) 載入 scheduler 的 register。

**ln40: 返回**
```assembly
ret
```
`ret` 指令等同於 `jr ra`，跳到 ra register 的位址。現在 ra 是 scheduler 的 ra，所以會跳到 scheduler 上次呼叫 swtch 的地方。

因此總結來說，swtch 是對稱的。Process 呼叫 `swtch(&p->context, &c->context)` 會保存自己的 context 並跳到 scheduler。等下次 scheduler 呼叫 `swtch(&c->context, &p->context)` 就會保存 scheduler 的 context 並跳回 process，從剛才的 swtch 返回。

---

### 3. Running → Waiting: `sys_sleep` → `sleep` → `sched`

這個轉換是 process 主動進入等待狀態，等 sleep 發生。

#### kernel/sysproc.c/sys_sleep()

```c
uint64
sys_sleep(void)
{
  int n;
  uint ticks0;

  argint(0, &n);
  if(n < 0)
    n = 0;
  acquire(&tickslock);
  ticks0 = ticks;
  while(ticks - ticks0 < n){
    if(killed(myproc())){
      release(&tickslock);
      return -1;
    }
    sleep(&ticks, &tickslock);
  }
  release(&tickslock);
  return 0;
}
```

**ln77-82: 獲取參數**
```c
int n;
uint ticks0;
argint(0, &n);
if(n < 0)
  n = 0;
```
讀取 sleep 的時間（以 ticks 為單位）。

**ln83-84: 記錄起始時間**
```c
acquire(&tickslock);
ticks0 = ticks;
```
持有 tickslock 並記錄當前 ticks。

**ln85-91: 等待 loop**
```c
while(ticks - ticks0 < n){
  if(killed(myproc())){
    release(&tickslock);
    return -1;
  }
  sleep(&ticks, &tickslock);
}
```
如果還沒到時間，就呼叫 sleep。Sleep 會釋放 tickslock，讓 process 進入 SLEEPING 狀態，等待被 wakeup。當 clockintr 呼叫 `wakeup(&ticks)` 時，這個 process 會被喚醒。

**ln92-93: 釋放 lock 並返回**
```c
release(&tickslock);
return 0;
```

---

#### kernel/proc.c/sleep() 

Sleep 讓 process 進入 SLEEPING 狀態，加入 waiting queue，然後呼叫 sched() 切換到 scheduler。

**ln699-703: 獲取 lock 和 channel**
```c
acquire(&p->lock);
if((cn = findchannel(chan)) == 0 && (cn = allocchannel(chan)) == 0) {
  panic("sleep: allocchannel");
}
release(lk);
```
這個順序非常關鍵！先拿 p->lock，再放 lk (tickslock)。

為什麼這樣？考慮如果順序相反：
1. 放 lk (tickslock)
2. 另一個 CPU 執行 clockintr，ticks++，呼叫 wakeup(&ticks)
3. 但這時候 p->state 還不是 SLEEPING，所以 wakeup 沒有效果
4. 拿 p->lock，設 p->state = SLEEPING
5. Lost wakeup！Process 永遠睡著

正確的順序確保：在放掉 lk 之後、設定 SLEEPING 之前，如果有 wakeup 發生，它會被 p->lock 擋住，等我們設好 SLEEPING 之後才能執行，就不會錯過。

**ln706-707: 設定 chan 和轉換到 SLEEPING**
```c
p->chan = chan;
p->state = SLEEPING;
```

**ln712: 更新 burst time**
```c
p->realbursttime = p->realbursttime + ticks - p->lastTticks;
```
累加這次 burst 的執行時間到 realbursttime。

**ln716-717: 更新 estimated burst time**
```c
p->estibursttime = (p->estibursttime + p->realbursttime) / 2;
p->realbursttime = 0;
```
使用 exponential averaging 更新估計的 burst time：
```
t(n+1) = (t(n) + T(n)) / 2
```
這是 Shortest Job First (SJF) scheduling 的核心，用於預測下次 burst 的長度。

重置 realbursttime 為 0，是為了準備記錄下次 burst。

**ln719-725: 加入 waiting queue**
```c
procstatelog(p);
if((pn = allocproclistnode(p)) == 0) {
  panic("sleep: allocproclistnode");
}
pushbackproclist(&cn->pl, pn);
release(&cn->lock);
```
分配一個 proclistnode，加到 channel 的 waiting queue 尾端。

**ln727: Context switch**
```c
sched();
```
切換到 scheduler。這個 process 不會被 schedule 直到有人呼叫 `wakeup(chan)`。

**ln730-734: 被喚醒後的清理**
```c
p->chan = 0;
release(&p->lock);
acquire(lk);
```
從 sched 返回代表被喚醒了。清除 p->chan，釋放 p->lock，重新獲取 caller 的 lock（例如: tickslock）。

---

### 4. Waiting → Ready: `clockintr` → `wakeup` → `pushintolist`

#### kernel/proc.c/wakeup()

Wakeup 喚醒在某個 channel 上睡眠的所有 process。

**ln746-749: 找到 channel**
```c
if((cn = findchannel(chan)) == 0) {
  return;
}
```
如果沒有這個 channel，代表沒有人在等，直接返回。

**ln750-769: 喚醒所有 waiting process**
```c
while((pn = popfrontproclist(&cn->pl)) != 0){
  p = pn->p;
  freeproclistnode(pn);
  acquire(&p->lock);
  
  if(p == myproc()) {
    panic("wakeup: wakeup self");
  }
  if(p->state != SLEEPING) {
    panic("wakeup: not sleeping");
  }
  if(p->chan != chan) {
    panic("wakeup: wrong channel");
  }
  
  p->state = RUNNABLE;
  procstatelog(p);
  pushintolist(p);
  
  release(&p->lock);
}
```
從 channel 的 waiting queue 逐一取出 process，檢查它們的狀態（應該是 SLEEPING，chan 應該匹配），然後設為 RUNNABLE 並加到 ready queue，完成 Waiting → Ready 轉換。

Assertion 確保 data structure 的 invariant：
- 不能喚醒自己
- Process 是 SLEEPING
- Channel 要匹配

**ln771-772: 釋放 channel**
```c
cn->used = 0;
release(&cn->lock);
```
Waiting queue 已經空了，釋放這個 channel（可以被其他 sleep 使用）。

---

#### kernel/proc.c/check_preempt()

check_preempt() 實現了立即 preemption 機制。在 wakeup 後（或 fork 後），立刻檢查被喚醒的 process 是否應該搶占當前執行的 process。

**ln1254-1257: 檢查是否有 current process**
```c
if(!myproc()){
  printf("NULL pointer to myproc()\n");
  return;
}
```

**ln1262-1268: 找出 ready queue 中優先權最高的 process**
```c
if(L1_queue.size > 0){
  p = L1_queue.head->next->p;
}else if(L2_queue.size > 0){
  p = L2_queue.head->next->p;
}else if(L3_queue.size > 0){
  p = L3_queue.head->next->p;
}else return;
```

**ln1271: 檢查 lock 狀態**
```c
if(mycpu()->noff != 0)return;
```
如果持有 lock 就不能搶占（會造成 deadlock）。

**ln1274-1283: Case 1 - 當前是 L1，ready queue 也有 L1**
```c
if(myproc()->priority >= 100){
  if(p->priority>=100){
    myproc()->realbursttime = myproc()->realbursttime + ticks - myproc()->lastTticks;
    myproc()->lastTticks = ticks;
    if(L1_cmp(p, myproc())){
      printf("pid:%d/%d preempt(1) myproc:%d/%d ticks=%d\n", 
             p->pid, p->priority, myproc()->pid, myproc()->priority, ticks);
      yield();
    }
  }
}
```
更新當前 process 的 realbursttime（已執行時間），然後用 L1_cmp 比較剩餘時間：
```c
int L1_cmp(struct proc *a, struct proc *b){
  int a_value = a->estibursttime - a->realbursttime;
  int b_value = b->estibursttime - b->realbursttime;
  if(a_value == b_value) return a->pid < b->pid;
  else return a_value < b_value;
}
```
如果 ready queue 的 process 剩餘時間更短，就 yield。這實現了 preemptive SJF。

**ln1286-1290: Case 2 - 當前是 L2，ready queue 有 L1**
```c
else if(myproc()->priority >= 50 && myproc()->priority <= 99){
  if(p->priority>=100){
    printf("pid:%d/%d preempt(2) myproc:%d/%d ticks=%d\n", 
           p->pid, p->priority, myproc()->pid, myproc()->priority, ticks);
    yield();
  }
}
```
L1 可以無條件搶占 L2。

**ln1292-1298: Case 3 - 當前是 L3，ready queue 有 L1 或 L2**
```c
else if(myproc()->priority <= 49){
  if(p->priority>=50){
    printf("pid:%d/%d preempt(3) myproc:%d/%d ticks=%d mycpu:%d\n", 
           p->pid, p->priority, myproc()->pid, myproc()->priority, ticks, cpuid());
    yield();
  }
}
```
L1 或 L2 都可以搶占 L3。

---

### 5. Running → Terminated: `sys_exit` → `exit` → `sched`

這個轉換是 process 結束執行。

#### kernel/sysproc.c/sys_exit()

```c
uint64
sys_exit(void)
{
  int n;
  argint(0, &n);
  exit(n);
  return 0;  // not reached
}
```
讀取 exit status（通常 0 代表正常結束，非 0 代表錯誤），然後呼叫 exit。

---

#### kernel/proc.c/exit() (ln409-447)

Exit 做的事情很多：清理資源、過繼 children （or 被 init 收養）、喚醒 parent、變成 ZOMBIE。

**ln440-441: 檢查不是 init**
```c
if(p == initproc)
  panic("init exiting");
```
Init process 不能 exit，因為它是所有 orphan process 的 parent。如果 init exit，那些 process 就沒人 wait 了。

**ln444-450: 關閉所有 open files**
```c
for(int fd = 0; fd < NOFILE; fd++){
  if(p->ofile[fd]){
    struct file *f = p->ofile[fd];
    fileclose(f);
    p->ofile[fd] = 0;
  }
}
```
Process 可能有多個 open file (stdin, stdout, 自己 open 的 file 等)。逐一呼叫 fileclose 來減少 reference count。

**ln452-455: 釋放 current directory**
```c
begin_op();
iput(p->cwd);
end_op();
p->cwd = 0;
```
`iput` 減少 inode 的 reference count。`begin_op` 和 `end_op` 是 file system transaction，確保操作的 atomic。

**ln457-460: 過繼 children 給 init**
```c
acquire(&wait_lock);
reparent(p);
```
Reparent 會把這個 process 的所有 children 的 parent pointer 改成 initproc。這樣這些 children 結束時，就有 init 會來 wait 它們。

**ln463: 喚醒 parent**
```c
wakeup(p->parent);
```
Parent 可能在 wait() 中睡眠（等 child 結束）。這個 wakeup 會喚醒 parent，讓它可以讀取 exit status。

**ln465-475: 轉換到 ZOMBIE**
```c
acquire(&p->lock);

p->xstate = status;
p->state = ZOMBIE;
procstatelog(p);

release(&wait_lock);

sched();
panic("zombie exit");
```
設定 xstate (exit status)，p->state = ZOMBIE (Running → Terminated)。

呼叫 sched() 切換到 scheduler。這個 process 再也不會被 schedule 了，因為 scheduler 只選 RUNNABLE 的 process。

p.s. 但如果從 sched 返回就 panic，因為這不應該發生。

---

#### kernel/proc.c/reparent()

```c
void
reparent(struct proc *p)
{
  struct proc *pp;

  for(pp = proc; pp < &proc[NPROC]; pp++){
    if(pp->parent == p){
      pp->parent = initproc;
      wakeup(initproc);
    }
  }
}
```
Loop 整個 proc table，找到所有 parent 是 p 的 process，把它們的 parent 改成 initproc。

呼叫 `wakeup(initproc)` 叫醒 init（如果它在 wait）。Init 會在 main loop 中不斷呼叫 wait，回收所有 ZOMBIE children。

---

### 6. Ready → Running: `scheduler` → `swtch` → `popreadylist` → `swtch`

這個轉換是 scheduler 選擇下一個要執行的 process。

#### kernel/proc.c/scheduler()

Scheduler 是每個 CPU 的 main loop，在系統啟動後就一直執行，永不返回。

**理解 Ready → Running 的完整循環**：
這個狀態轉換涉及 scheduler 的一個完整迭代：
1. **第一個 swtch**：從上一個 process 返回到 scheduler
2. **scheduler 繼續執行**：選擇下一個 process
3. **popreadylist**：從 ready queue 取出 process
4. **第二個 swtch**：切換到新 process (Ready → Running)

---

**ln555-556: 初始化 sorted lists**
```c
initsortedproclist(&L1_queue, L1_cmp);
initsortedproclist(&L2_queue, L2_cmp);
```
初始化 L1 和 L2 的 sorted lists，設定比較函數。

**ln558-561: Infinite loop**
```c
c->proc = 0;
for(;;){
  intr_on();
```
設定 `c->proc = 0` 代表這個 CPU 沒有在執行任何 process（在執行 scheduler）。

`intr_on()` 啟用 interrupt 是由於 scheduler 可能會在這裡等很久（如果沒有 RUNNABLE process），需要能收到 interrupt (例如: keyboard input 喚醒某個 process)。

**ln562-571: 選擇 process (從 ready queue pop)**
```c
if((p = popL1_queue()) == 0){
  if((p = popL2_queue()) == 0) {
    if((p = popreadylist()) == 0) {
      continue;
    }
  }
}
```
按照 L1 > L2 > L3 的順序選 process。如果都沒有 RUNNABLE process，繼續 loop（等待 interrupt）。

**關鍵步驟**：
1. 先從 ready queue **pop** 出一個 process
2. 然後才呼叫 **swtch** 切換到該 process

**ln573-576: 檢查 state**
```c
acquire(&p->lock);
if(p->state != RUNNABLE) {
  panic("scheduler: p->state != RUNNABLE");
}
```
確保選出來的 process 真的是 RUNNABLE。這是 assertion，如果 fail 代表 data structure 有 bug。

**ln580-584: 轉換到 RUNNING**
```c
p->startrunningticks = ticks;
p->lastTticks = ticks;
p->state = RUNNING;
c->proc = p;
procstatelog(p);
```
記錄開始執行的時間（用於計算 time slice 和 burst time），設定 p->state = RUNNING (Ready → Running)，設定 `c->proc = p` (這個 CPU 正在執行這個 process)。

`lastTticks` 用於追蹤上次更新 realbursttime 的時間。

**ln585: Context switch (第二個 swtch - 切換到新 process)**
```c
swtch(&c->context, &p->context);
```
這是關鍵的一行，它可以：
1. 把 scheduler 的 register 存到 c->context
2. 從 p->context 載入 process 的 register
3. `ret` 到 process 的 ra

對於新創建的 process，ra 是 forkret，所以會跳到 forkret。對於之前被 yield/sleep 的 process，ra 是 sched 中 swtch 的下一條指令，所以會返回到 sched，然後 sched 返回到 yield/sleep，繼續執行。

**ln589-591: 清理 (第一個 swtch - 從 process 返回)**
```c
c->proc = 0;
release(&p->lock);
```
從 swtch 返回代表 process 又呼叫了 sched (yield/sleep/exit)。設定 `c->proc = 0`，釋放 p->lock。

此時 scheduler 會繼續執行，呼叫 update_priority()，然後從 ready queue 選擇下一個 process。

**ln594: 更新 priority (aging 實作)**
```c
update_priority();
```
定期呼叫 update_priority 來實作 aging 機制。它會檢查所有 RUNNABLE process，如果等太久就增加 priority。

# Bonus
## convoy

創建Process 4 (P4)為L1 queue，跑非常久的cpu burst。創建Proceess 5(P5)在L3 queue
測資成功條件: 在P5 aging到L1的那一刻就preempt P4

這個測資可以測驗幾件事:
1. aging的實作，是否有包含L3 queue換至L1 queue (public testcase已有L3至L2, 和L2至L1)
2. aging prioirty的更新頻率是否夠快。在此例中每個tick都更新是最好，如果不行也至少要在20tick aging的更新時間去更新。否則在此例中就會使得長cpu burst的P4，完全佔據cpu，並且其他process透過aging也無法preempt