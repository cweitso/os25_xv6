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

這個函式的呼叫時機是：當 kernel 要返回 user space 時（例如 system call 結束、trap 處理完畢等）。它的目的是設定好環境，讓之後從 user space 來的 trap 可以正確處理。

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

為什麼要把這些存到 trapframe？因為等一下 uservec 會需要這些資訊來切換到 kernel 環境，但 uservec 是在 user page table 的環境下執行的，不能直接存取 kernel 的全域變數。Trapframe 在 user page table 和 kernel page table 中都有 mapping（在 TRAPFRAME 這個固定的虛擬位址），所以 uservec 可以透過 trapframe 取得這些資訊。

p.s. 同理當初 mp1 做 ecall 從 uservec 到 kernelvec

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
`sstatus.SPP` bit 記錄了 trap 發生前的 privilege mode。0 代表 user mode，1 代表 supervisor mode。如果不是 0，代表有 bug（例如從 kernel mode 跳到 uservec）。

**ln46: 設定 kernel 的 trap handler**
```c
w_stvec((uint64)kernelvec);
```
現在已經在 kernel 了，所以把 stvec 改成 kernelvec。這樣如果在 kernel 執行期間又發生 interrupt（例如又來一個 timer interrupt），就會走 kernelvec → kerneltrap 的路徑，而不是 uservec → usertrap。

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

`wakeup(&ticks)` 會喚醒所有在 `&ticks` 這個 channel 上睡眠的 process。例如 `sleep` system call 會讓 process 在 `&ticks` 上睡眠，等 ticks 增加到某個值後，`clockintr` 的 `wakeup` 就會喚醒它們。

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
- Process 在某個 channel 的 waiting queue 中

**ZOMBIE → Terminated**
- 意義：process 已經執行完畢，但還沒被 parent 回收
- 對應課程中介紹過的 "Terminated" 狀態

---

## Process State Transitions

(To be continued)