# Team Members & Contributions

 ### 1. **資工系碩一 114062545 左晁瑋**
 ### 2. **資工系碩一 114062594 吳嘉榮**

| 工作項目 | 分工 |
| -------- | -------- |
| Trace Code | 左晁瑋 & 吳嘉榮 |
| 功能實作 | 左晁瑋 & 吳嘉榮 |
| 文件撰寫 | 左晁瑋 & 吳嘉榮 |
| 功能測試 & Debug | 左晁瑋 & 吳嘉榮 |

# Trace Code
1. How does xv6 run a user program?
    1. kernel/main.c/main()
        - ln31 呼叫userinit()初始化第一個user process
        - ln44 呼叫scheduler()開始排程
    2. kernel/proc.c/scheduler()
        - ln474 迴圈遍歷所有process
        - ln477 若process state為RUNNABLE
        - ln482 將process state改為RUNNING
        - ln484 呼叫swtch(&c->context, &p->context)切換context
    3. kernel/switch.S
        - ln10-23 將當前context (scheduler's registers) 存到old context (a0)
        - ln25-38 從new context (a1，即process's context) 載入registers
        - ln40 ret返回，此時ra已被設定為forkret
    4. kernel/proc.c/forkret()
        - ln538 釋放process lock
        - ln540-546 若為第一次執行則初始化file system
        - ln549 呼叫usertrapret()
    5. kernel/trap.c/usertrapret()
        - ln98 關閉interrupt
        - ln101-102 設定stvec指向trampoline中的uservec
        - ln106-109 設定trapframe的kernel相關資訊 (satp, sp, trap handler, hartid)
        - ln115-118 設定sstatus，清除SPP為user mode，啟用SPIE
        - ln121 設定sepc為saved user pc
        - ln124 準備user page table的satp值
        - ln130 跳至trampoline.S中的userret
    6. kernel/trampoline.S/userret: (Note: In userinit function, we put initcode into the user page table)
        - ln108-110 切換到user page table (寫入satp並flush TLB)
        - ln112 設定a0為TRAPFRAME地址
        - ln115-144 從TRAPFRAME恢復所有user registers
        - ln147 恢復a0 register
        - ln151 執行sret返回user mode，PC跳至sepc (對initcode來說是0)
    7. kernel/exec.c/exec()
        - initcode執行後會呼叫exec系統呼叫來載入/init程式
        - ln36-40 開啟並讀取ELF header
        - ln43-47 檢查ELF header/magic number
        - ln49-50 呼叫proc_pagetable()建立新的page table
        - ln53-63 遍歷program headers，讀取並載入program segments
        - ln64-65 呼叫uvmalloc()分配記憶體，flags2perm將ELF flags轉換為PTE permissions
        - ln68 呼叫loadseg()載入segment資料到實體記憶體
        - ln81-85 分配user stack (兩個pages，第一個作為guard page)
        - ln86 呼叫uvmclear()清除guard page的PTE_U flag
        - ln91-121 將arguments push到stack
        - ln124-128 更新process的pagetable, sz, epc (entry point) 和sp
        - ln129 呼叫proc_freepagetable()釋放舊的page table
        
2. How does xv6 allocate physical memory and map it into the process’s virtual address space?
    1. user/user.h/sbrk(): system call interface
    2. user/usys.pl
        - user/user.S ln100 load SYS_sbrk對應的bit到a7, ln101觸發ecall，即system call
        - kernel/trampoline.S/uservec 儲存當前變數，ln98跳至usertrap
        - kernel/trap.c/usertrap ln65呼叫syscall
        - kernel/syscall.c/syscall ln157呼叫syscall陣列中對應的sys_sbrk
    3. kernel/sysproc.c/sys_sbrk() 把a0 register的參數傳入growproc
    4. kernel/proc.c/growproc() ln275 若傳入n > 0呼叫uvmalloc，若 n < 0則呼叫uvmdealloc (此處只討論uvmalloc)
    5. kernel/vm.c/uvmalloc()
        - 呼叫kalloc分配一塊記憶體
        - 呼叫mappages，並傳入virtual address, physical address
    6. kernel/vm.c/mappages
        - 在記憶體區段內以page為單位，從開頭到最後，把每個page的PTE都寫上正確的physical address，更新PTE_V為1，其他的FLAG則依照function parameter

# Implementations

## 1. Print Page Table

**目標**：在 `kernel/vm.c` 中實作 `vmprint()` 來遍歷並 print 顯示出 xv6 的三層 page table 結構

### Steps：

### 1.1 建立遞迴 helper function `vmprint_recursive()`

此函數負責遞迴遍歷 page table 的每一層，並依照層級縮排顯示 PTE 資訊

```c
void vmprint_recursive(pagetable_t pagetable, int level, uint64 va_base)
{
  // 遍歷當前 page table 的 512 個 PTE
  for (int i = 0; i < 512; i++)
  {
    pte_t pte = pagetable[i];

    // 跳過無效的 PTE
    if ((pte & PTE_V) == 0)
      continue;

    // 計算當前 PTE 對應的虛擬地址
    // 根據 level 決定 shift 的位數: level 2 -> shift 30, level 1 -> shift 21, level 0 -> shift 12
    uint64 va = va_base | ((uint64)i << (12 + 9 * level));

    // 輸出縮排: 每層縮排 2 空格，總縮排 = 2 * (3 - level - 1)
    for (int j = 0; j < (2 - level); j++)
      printf(" ");

    // 輸出 PTE index 和完整的 64-bit PTE 值
    printf("%d: pte=%p", i, pte);

    // 計算並輸出虛擬地址和物理地址 (不含 offset)
    uint64 pa = PTE2PA(pte);
    printf(" va=%p pa=%p", va, pa);

    // 輸出 PTE flags
    if (pte & PTE_V) printf(" V");
    if (pte & PTE_R) printf(" R");
    if (pte & PTE_W) printf(" W");
    if (pte & PTE_X) printf(" X");
    if (pte & PTE_U) printf(" U");
    printf("\n");

    // 判斷是否為分支 PTE (指向下一層 page table)
    // 分支 PTE 的特徵: V=1 但 R=W=X=0
    if ((pte & PTE_V) && !(pte & (PTE_R | PTE_W | PTE_X)))
    {
      // 遞迴處理 lower-level page table
      if (level > 0)
      {
        uint64 child = PTE2PA(pte);
        vmprint_recursive((pagetable_t)child, level - 1, va);
      }
    }
  }
}
```

### 1.2 實作主函數 `vmprint()`

```c
void vmprint(pagetable_t pagetable)
{
  printf("page table %p\n", pagetable);
  vmprint_recursive(pagetable, 2, 0);
}
```

**概念說明**：

1. **三層頁表結構**：RISC-V Sv39 使用 39-bit 虛擬地址，分為三個 9-bit 索引 (L2, L1, L0) 和 12-bit offset
2. **虛擬地址計算**：
    - Level 2: va = i << 30 (左移 30 bits)
    - Level 1: va = base | (i << 21)
    - Level 0: va = base | (i << 12)
3. **分支 PTE 識別**：只有 V bit 為 1，但 R/W/X 都為 0 的 PTE 才是指向下層 page table 的分支 node
4. **物理地址轉換**：使用 `PTE2PA()` macro 將 PTE 轉換為物理地址

---

## 2. Add a read only share page (vDSO)

**目標**：為每個 process 分配一個 read-only share page，映射到固定虛擬地址 `USYSCALL`，用於存放 process 的 PID，避免開銷大的 system call

### Steps: 

### 2.1 修改 `kernel/proc.h`

在 `struct proc` 中新增指向 usyscall page 的指標：

```c
struct proc {
  struct spinlock lock;
  ...
  pagetable_t pagetable;       // User page table
  struct usyscall *usyscall;   // vDSO page (新增)
  ...
};
```

### 2.2 修改 `kernel/proc.c/allocproc()`

在分配新 process 時，配置並初始化 usyscall page：

```c
static struct proc* allocproc(void)
{
  ...

  // Allocate a page for usyscall
  if ((p->usyscall = (struct usyscall *)kalloc()) == 0)
  {
    freeproc(p);
    release(&p->lock);
    return 0;
  }

  // Initialize the usyscall page with current PID
  p->usyscall->pid = p->pid;

  ...
}
```

### 2.3 修改 `kernel/proc.c/proc_pagetable()`

將 usyscall page 映射到 user page table 的固定位址 `USYSCALL`：

```c
pagetable_t proc_pagetable(struct proc *p)
{
  ...

  // Map the usyscall page at USYSCALL (read-only for user)
  if (mappages(p->pagetable, USYSCALL, PGSIZE,
               (uint64)(p->usyscall), PTE_R | PTE_U) < 0)
  {
    uvmunmap(p->pagetable, TRAMPOLINE, 1, 0);
    uvmfree(p->pagetable, 0);
    return 0;
  }

  return p->pagetable;
}
```

### 2.4 修改 `kernel/proc.c/proc_freepagetable()`

釋放 page table 時，取消映射 usyscall page (但不釋放 physical memory)：

```c
void proc_freepagetable(pagetable_t pagetable, uint64 sz)
{
  uvmunmap(pagetable, TRAMPOLINE, 1, 0);
  uvmunmap(pagetable, TRAPFRAME, 1, 0);
  uvmunmap(pagetable, USYSCALL, 1, 0);  // 新增: 取消映射 usyscall
  uvmfree(pagetable, sz);
}
```

### 2.5 修改 `kernel/proc.c/freeproc()`

釋放 process 時，釋放 usyscall page 的 physical memory：

```c
static void freeproc(struct proc *p)
{
  if (p->trapframe)
    kfree((void *)p->trapframe);
  p->trapframe = 0;

  // Free usyscall page
  if (p->usyscall)
    kfree((void *)p->usyscall);
  p->usyscall = 0;

  if (p->pagetable)
    proc_freepagetable(p->pagetable, p->sz);
  ...
}
```

**概念說明：**

1. **唯讀映射**：使用 `PTE_R | PTE_U`，允許 user space 讀取但不可寫入
2. **固定地址映射**：`USYSCALL` 在 `kernel/memlayout.h` 中定義為固定虛擬地址
3. **記憶體管理**：
    - `kalloc()` 分配 physical memory
    - `mappages()` 建立虛擬到實體地址的映射
    - `uvmunmap()` 取消映射 (do_free=0 表示不釋放 physical memory)
    - `kfree()` 釋放 physical memory
4. **生命週期**：usyscall 頁面在 process 創建時 allocate，在 process 銷毀時 free

p.s. 這樣的實作方式確保：

- 每個 process 都有獨立的 usyscall 頁面
- User space 可以直接讀取 PID，無需 system call
- 正確的記憶體分配與釋放，避免 memory leak

## 3. Generate a Page Fault

### 3.1 lazy allocation
目標: 把要做lazy allocation的記憶體區段，對應到的page，更新其PTE在page table，只要註明PTE_V是0即可
allocate的trace code順序: `sysproc/sys_sbrk` -> `proc.c/growproc`
此處改寫growproc，分成輸入參數n為正值/負值二個情況討論:
- n是正值，要增加記憶體:
    - 在記憶體區段中以page為單位跑迴圈，每個page呼叫`vm.c/walk`，會在page table從outer layer往下逐步traverse，把page table的page都建起來，而記憶體的page暫不allocate，把對應的PTE設零，代表`PTE_V`也是零，首次存取會觸發page fault
- n是負值，要減少記憶體:
    - 呼叫`vm.c/uvmdealloc`，再呼叫`vm.c/uvmunmap`
        - 若該page在memory裡，呼叫kfree釋放記憶體，清零PTE (原程式碼已實作)
        - 若該page尚未allocate，因為沒有實體記憶體，不用kfree，清零PTE即可

`proc.c/growproc`
```c
  if (n > 0)
  {
    // update page table lv2, lv1 valid bit (should be valid)
    uint a = PGROUNDUP(sz-1);
    if(a > sz + n - 1){
      uint64 last = PGROUNDDOWN(sz + n - 1);
      for (;;)
      {
        pte_t *pte = walk(myproc()->pagetable, a, 1);
        *pte = 0;// clear out
        if (a == last)break;
        a += PGSIZE;
      }
    }
    p->sz = sz + n;
    return 0;
  }
  else if (n < 0)
  {
    sz = uvmdealloc(p->pagetable, sz, sz + n);
  }
```
`vm.c/uvmunmap`
```c
for (a = va; a < va + npages * PGSIZE; a += PGSIZE)
  {
    if ((pte = walk(pagetable, a, 0)) == 0)
      panic("uvmunmap: walk");
    // mp3: ignore invalid page
    if ((*pte & PTE_V) == 0){
      *pte = 0;
      continue;
    }
```

### 3.2 handle page fault
目標: 從trap觸發點開始呼叫，最終把page fault要存取的page載入記憶體，更新PTE

在`kernel/trap.c`，r_scause() == 13代表load page fault, 15代表store page fault，任一發生即呼叫`handle_pgfault()`
```c
else if(r_scause() == 13 || r_scause() == 15)
  {
    // mp3: page fault
    handle_pgfault();
  }
```
在`kernel/paging.c`，從r_stval()得到page fault發生的記憶體位址`va`，再得到對應的page`sz`。呼叫uvmalloc會在`sz`的位址，allocate一個page大小的記憶體，並把新的PTE寫入到page table中
新創建的page table必須有PTE flags: `PTE_U PTE_R PTE_W PTE_X`，其中`PTE_U PTE_R`在`uvmalloc`裡已會寫入，要額外傳入`PTE_W PTE_X`作為permission參數
```c
int handle_pgfault()
{
    /* Find the address that caused the fault */
    uint64 va = r_stval();
    // sz is the start address of page table that include va
    uint64 sz = PGROUNDDOWN(va);

    // check if this page is in disk
    pte_t *pte;
    pte = walk(myproc()->pagetable, sz, 0);

    if((*pte) & PTE_S)
    {
        //swap from disk to memory
        begin_op();
        uint64 blockno = PTE2BLOCKNO(*pte);
        char *pa = kalloc();
        read_page_from_disk(ROOTDEV, pa, blockno);
        bfree_page(ROOTDEV, blockno);
        uint64 original_BIT = *pte & PXMASK;
        *pte = (PA2PTE(pa) | original_BIT | PTE_V) & (~PTE_S);
        end_op();
    }
    else uvmalloc(myproc()->pagetable, sz, sz + PGSIZE, PTE_W | PTE_X | PTE_U | PTE_R);

    return 0;
}
```



## 4. Demand Paging and Swapping

### 4.1 swap out to disk
`vm.c/madvise` 當input advice設為`MADV_DONTNEED`時，進行swap out。先決定記憶體位址`base, base+len`對應到的page區段後，檢查所有的page並swap out。在執行swap out的function call前後需要加上`begin_op() end_op()`來確保disk log不會遇到interleave

核心程式分別是:
- `uint64 blockno = balloc_page(ROOTDEV);` 在disk分配1個page的空間(8個block)
- `write_page_to_disk(ROOTDEV, (char *)PTE2PA(*pte), blockno);` 寫入disk
- `kfree((void *)PTE2PA(*pte));` 將原本的記憶體空間釋放

```c
else if(advice == MADV_DONTNEED)
  {
    // try to swap to disk
    pte_t *pte;
    uint64 a = PGROUNDDOWN(base);
    uint64 last = PGROUNDDOWN(base + len - 1);
    for (;;)
    {
      if ((pte = walk(myproc()->pagetable, a, 0)) == 0)return -1;
      if(*pte & PTE_V)
      {
        //swap from memory to disk
        begin_op();
        uint64 blockno = balloc_page(ROOTDEV);
        write_page_to_disk(ROOTDEV, (char *)PTE2PA(*pte), blockno);
        kfree((void *)PTE2PA(*pte));
        /* Create a PTE from a BLOCKNO and flag bits */
        *pte = BLOCKNO2PTE(blockno) | PTE_FLAGS(*pte);
        *pte = (*pte | PTE_S) & (~PTE_V);
        end_op();
      }
      if (a == last)break;
      a += PGSIZE;
    }
```

### 4.2 swap back to memory
同樣在`vm.c/madvise`，和swap out to disk有類似的搜尋，這裡是找`PTE_S`為1的page，找到了就執行:
- `char *pa = kalloc();` 分配一塊記憶體`pa`
- `read_page_from_disk(ROOTDEV, pa, blockno);`讀取disk的內容至記憶體`pa`裡
- `bfree_page(ROOTDEV, blockno);` 釋放disk空間
```c
else if(advice == MADV_WILLNEED)
{
  // try to swap to memory
  pte_t *pte;
  uint64 a = PGROUNDDOWN(base);
  uint64 last = PGROUNDDOWN(base + len - 1);
  for (;;)
  {
    if ((pte = walk(myproc()->pagetable, a, 0)) == 0)return -1;
    if(*pte & PTE_S)
    {
      //swap from disk to memory
      begin_op();
      uint64 blockno = PTE2BLOCKNO(*pte);
      char *pa = kalloc();
      read_page_from_disk(ROOTDEV, pa, blockno);
      bfree_page(ROOTDEV, blockno);
      *pte = (PA2PTE(pa) | PTE_V) & (~PTE_S);
      end_op();
    }else if((*pte & PTE_V) == 0)
    {
      // lazy allocation
      char *pa = kalloc();
      *pte = (PA2PTE(pa) | PTE_V | PTE_W | PTE_X | PTE_U | PTE_R) & (~PTE_S);
    }

    if (a == last)break;
    a += PGSIZE;
  }
}
```

### 4.3 modify vmprint_recursive
如果`PTE_S`是1，要印出`blockno`, `S`
```c
if (pte & PTE_S) printf(" blockno=%p", pa >> PGSHIFT);
...省略中間
if (pte & PTE_S) printf(" S");
```

# Bonus

## Read-only Shared Page Fork Test

### 測資考驗

測試 fork 後 read-only shared page 的行為，驗證父子 process 是否有獨立的 read-only page 且包含正確的 PID。

### 測資內容

**Step 1: 父 process 初始化檢查**

- 通過 `getpid()` 和 `ugetpid()` 獲取 PID
- **檢查**：兩者返回值是否一致

**Step 2: Fork 創建子 process**

- 調用 `fork()` 創建子 process
- **檢查**：fork 是否成功

**Step 3: 子 process 驗證**

- 獲取子 process 的 PID
- **檢查 1**：`getpid()` 和 `ugetpid()` 是否一致
- **檢查 2**：子 process PID 與父 process PID 不同
- **檢查 3**：從 read-only page 讀到自己的 PID（而非父 process 的）

**Step 4: 父 process 再次驗證**

- 等待子 process 結束
- **檢查**：父 process 的 PID 和 read-only page 內容未改變

### 正確解答

**Step 1: 父 process 初始化**

```
fork test starting
parent pid: 3
```

**驗證**：

- `getpid()` 返回 3
- `ugetpid()` 返回 3（從 USYSCALL read-only page 讀取）
- 兩者一致，read-only page 已正確映射和初始化

**Step 2: Fork 後子 process 運行**

```
child pid: 4
```

**驗證**：

- 子 process 的 `getpid()` 返回 4
- 子 process 的 `ugetpid()` 返回 4
- 讀到自己的 PID，而非父 process 的 PID 3

**內存佈局解說 (並未實際 implement `vmprint()` 至實際 test case 中，僅為結構示意說明)**：

```bash
xv6 kernel is booting

hart 2 starting
hart 1 starting
init: starting sh
$ mp3_bonus_fork
fork test starting
parent pid: 3
# Step 1: Parent process page table
page table 0x0000000087f4e000
  0: pte=0x0000000021fd2801 va=0x0000000000000000 pa=0x0000000087f4a000 V
    0: pte=0x0000000021fd2401 va=0x0000000000000000 pa=0x0000000087f49000 V
      0: pte=0x0000000021fd2c5b va=0x0000000000000000 pa=0x0000000087f4b000 V R X U
      1: pte=0x0000000021fd2017 va=0x0000000000001000 pa=0x0000000087f48000 V R W U
      2: pte=0x0000000021fd1c07 va=0x0000000000002000 pa=0x0000000087f47000 V R W
      3: pte=0x0000000021fd18d7 va=0x0000000000003000 pa=0x0000000087f46000 V R W U
  255: pte=0x0000000021fd3401 va=0x0000003fc0000000 pa=0x0000000087f4d000 V
    511: pte=0x0000000021fd3001 va=0x0000003fffe00000 pa=0x0000000087f4c000 V
      509: pte=0x0000000021fdc453 va=0x0000003fffffd000 pa=0x0000000087f71000 V R U
      510: pte=0x0000000021fd78c7 va=0x0000003fffffe000 pa=0x0000000087f5e000 V R W
      511: pte=0x0000000020001c4b va=0x0000003ffffff000 pa=0x0000000080007000 V R X

child pid: 4
# Step 2: Child process page table
page table 0x0000000087f6e000
  0: pte=0x0000000021fd4001 va=0x0000000000000000 pa=0x0000000087f50000 V
    0: pte=0x0000000021fd4401 va=0x0000000000000000 pa=0x0000000087f51000 V
      0: pte=0x0000000021fd805b va=0x0000000000000000 pa=0x0000000087f60000 V R X U
      1: pte=0x0000000021fd4817 va=0x0000000000001000 pa=0x0000000087f52000 V R W U
      2: pte=0x0000000021fd4c07 va=0x0000000000002000 pa=0x0000000087f53000 V R W
      3: pte=0x0000000021fdb4d7 va=0x0000000000003000 pa=0x0000000087f6d000 V R W U
  255: pte=0x0000000021fdbc01 va=0x0000003fc0000000 pa=0x0000000087f6f000 V
    511: pte=0x0000000021fd7c01 va=0x0000003fffe00000 pa=0x0000000087f5f000 V
      509: pte=0x0000000021fdc053 va=0x0000003fffffd000 pa=0x0000000087f70000 V R U
      510: pte=0x0000000021fd3cc7 va=0x0000003fffffe000 pa=0x0000000087f4f000 V R W
      511: pte=0x0000000020001c4b va=0x0000003ffffff000 pa=0x0000000080007000 V R X

fork test: OK
```

```
ex: 
父 process:  VA 0x3fffffd000  →  PA 0x87f71000  →  [pid = 3]
子 process:  VA 0x3fffffd000  →  PA 0x87f70000  →  [pid = 4]
```

p.s. 虛擬地址相同，但映射到不同物理頁面

**Step 3: 父 process 最終驗證**

```
fork test: OK
```

**驗證**：

- 父 process 的 `getpid()` 和 `ugetpid()` 仍返回 3
- Fork 操作未破壞父 process 的 read-only page

## page fault on disk
測試page fault若發生在disk要如何處理

測資內容:
- 用sbrk lazy allocate三個page
- access memory，觸發page fault，allocate memory
    - 檢查: 是否有allocate memory
- 呼叫madvise，swap至disk
- 再次access memory，觸發page fault，swap back to memory
    - 檢查: 是否有實作page fault，但是在disk裡的處理
    
正確解答:
```
page table 0x0000000087f4e000
  0: pte=0x0000000021fd2801 va=0x0000000000000000 pa=0x0000000087f4a000 V
    0: pte=0x0000000021fd2401 va=0x0000000000000000 pa=0x0000000087f49000 V
      0: pte=0x0000000021fd2c5b va=0x0000000000000000 pa=0x0000000087f4b000 V R X U
      1: pte=0x0000000021fd2017 va=0x0000000000001000 pa=0x0000000087f48000 V R W U
      2: pte=0x0000000021fd1c07 va=0x0000000000002000 pa=0x0000000087f47000 V R W
      3: pte=0x0000000021fd18d7 va=0x0000000000003000 pa=0x0000000087f46000 V R W U
  255: pte=0x0000000021fd3401 va=0x0000003fc0000000 pa=0x0000000087f4d000 V
    511: pte=0x0000000021fd3001 va=0x0000003fffe00000 pa=0x0000000087f4c000 V
      509: pte=0x0000000021fdc413 va=0x0000003fffffd000 pa=0x0000000087f71000 V R U
      510: pte=0x0000000021fd78c7 va=0x0000003fffffe000 pa=0x0000000087f5e000 V R W
      511: pte=0x0000000020001c4b va=0x0000003ffffff000 pa=0x0000000080007000 V R X
# Step2: after page fault
page table 0x0000000087f4e000
  0: pte=0x0000000021fd2801 va=0x0000000000000000 pa=0x0000000087f4a000 V
    0: pte=0x0000000021fd2401 va=0x0000000000000000 pa=0x0000000087f49000 V
      0: pte=0x0000000021fd2c5b va=0x0000000000000000 pa=0x0000000087f4b000 V R X U
      1: pte=0x0000000021fd2017 va=0x0000000000001000 pa=0x0000000087f48000 V R W U
      2: pte=0x0000000021fd1c07 va=0x0000000000002000 pa=0x0000000087f47000 V R W
      3: pte=0x0000000021fd18d7 va=0x0000000000003000 pa=0x0000000087f46000 V R W U
      4: pte=0x0000000021fd3cdf va=0x0000000000004000 pa=0x0000000087f4f000 V R W X U
  255: pte=0x0000000021fd3401 va=0x0000003fc0000000 pa=0x0000000087f4d000 V
    511: pte=0x0000000021fd3001 va=0x0000003fffe00000 pa=0x0000000087f4c000 V
      509: pte=0x0000000021fdc413 va=0x0000003fffffd000 pa=0x0000000087f71000 V R U
      510: pte=0x0000000021fd78c7 va=0x0000003fffffe000 pa=0x0000000087f5e000 V R W
      511: pte=0x0000000020001c4b va=0x0000003ffffff000 pa=0x0000000080007000 V R X
# Step3: swapped out
page table 0x0000000087f4e000
  0: pte=0x0000000021fd2801 va=0x0000000000000000 pa=0x0000000087f4a000 V
    0: pte=0x0000000021fd2401 va=0x0000000000000000 pa=0x0000000087f49000 V
      0: pte=0x0000000021fd2c5b va=0x0000000000000000 pa=0x0000000087f4b000 V R X U
      1: pte=0x0000000021fd2017 va=0x0000000000001000 pa=0x0000000087f48000 V R W U
      2: pte=0x0000000021fd1c07 va=0x0000000000002000 pa=0x0000000087f47000 V R W
      3: pte=0x0000000021fd18d7 va=0x0000000000003000 pa=0x0000000087f46000 V R W U
      4: pte=0x00000000001242de va=0x0000000000004000 pa=0x0000000000490000 blockno=0x0000000000000490 R W X U S
  255: pte=0x0000000021fd3401 va=0x0000003fc0000000 pa=0x0000000087f4d000 V
    511: pte=0x0000000021fd3001 va=0x0000003fffe00000 pa=0x0000000087f4c000 V
      509: pte=0x0000000021fdc413 va=0x0000003fffffd000 pa=0x0000000087f71000 V R U
      510: pte=0x0000000021fd78c7 va=0x0000003fffffe000 pa=0x0000000087f5e000 V R W
      511: pte=0x0000000020001c4b va=0x0000003ffffff000 pa=0x0000000080007000 V R X
# Step4: after swap-in fault
page table 0x0000000087f4e000
  0: pte=0x0000000021fd2801 va=0x0000000000000000 pa=0x0000000087f4a000 V
    0: pte=0x0000000021fd2401 va=0x0000000000000000 pa=0x0000000087f49000 V
      0: pte=0x0000000021fd2c5b va=0x0000000000000000 pa=0x0000000087f4b000 V R X U
      1: pte=0x0000000021fd2017 va=0x0000000000001000 pa=0x0000000087f48000 V R W U
      2: pte=0x0000000021fd1c07 va=0x0000000000002000 pa=0x0000000087f47000 V R W
      3: pte=0x0000000021fd18d7 va=0x0000000000003000 pa=0x0000000087f46000 V R W U
      4: pte=0x0000000021fd3cdf va=0x0000000000004000 pa=0x0000000087f4f000 V R W X U
  255: pte=0x0000000021fd3401 va=0x0000003fc0000000 pa=0x0000000087f4d000 V
    511: pte=0x0000000021fd3001 va=0x0000003fffe00000 pa=0x0000000087f4c000 V
      509: pte=0x0000000021fdc413 va=0x0000003fffffd000 pa=0x0000000087f71000 V R U
      510: pte=0x0000000021fd78c7 va=0x0000003fffffe000 pa=0x0000000087f5e000 V R W
      511: pte=0x0000000020001c4b va=0x0000003ffffff000 pa=0x0000000080007000 V R X
```
## madvise 處理
測資考驗: 
1. 對於disk, memory交錯的一塊記憶體，統一用madvise MADV_DONTNEED能否全部swap out
2. 對於未allocate的memory，用madvise MADV_WILLNEED，能否順利allocate

測資內容:
- 用sbrk lazy allocate三個page
- 呼叫madvise MADV_WILLNEED，把第二個page allocate至memory
    - 這裡檢查是否有實作
- memory access第一個、第三個page，同樣allocate至memory
- 呼叫madvise MADV_DONTNEED，把第二個page swap out
- 呼叫madvise MADV_DONTNEED，把一到三個page一起swap out
    - 這裡檢查，若swap out的範圍中，並不是全部都在記憶體裡要如何處理
    
正確解答:
```
page table 0x0000000087f4e000
  0: pte=0x0000000021fd2801 va=0x0000000000000000 pa=0x0000000087f4a000 V
    0: pte=0x0000000021fd2401 va=0x0000000000000000 pa=0x0000000087f49000 V
      0: pte=0x0000000021fd2c5b va=0x0000000000000000 pa=0x0000000087f4b000 V R X U
      1: pte=0x0000000021fd2017 va=0x0000000000001000 pa=0x0000000087f48000 V R W U
      2: pte=0x0000000021fd1c07 va=0x0000000000002000 pa=0x0000000087f47000 V R W
      3: pte=0x0000000021fd18d7 va=0x0000000000003000 pa=0x0000000087f46000 V R W U
  255: pte=0x0000000021fd3401 va=0x0000003fc0000000 pa=0x0000000087f4d000 V
    511: pte=0x0000000021fd3001 va=0x0000003fffe00000 pa=0x0000000087f4c000 V
      509: pte=0x0000000021fdc413 va=0x0000003fffffd000 pa=0x0000000087f71000 V R U
      510: pte=0x0000000021fd78c7 va=0x0000003fffffe000 pa=0x0000000087f5e000 V R W
      511: pte=0x0000000020001c4b va=0x0000003ffffff000 pa=0x0000000080007000 V R X
# MADVISE Step2: after WILLNEED page2
page table 0x0000000087f4e000
  0: pte=0x0000000021fd2801 va=0x0000000000000000 pa=0x0000000087f4a000 V
    0: pte=0x0000000021fd2401 va=0x0000000000000000 pa=0x0000000087f49000 V
      0: pte=0x0000000021fd2c5b va=0x0000000000000000 pa=0x0000000087f4b000 V R X U
      1: pte=0x0000000021fd2017 va=0x0000000000001000 pa=0x0000000087f48000 V R W U
      2: pte=0x0000000021fd1c07 va=0x0000000000002000 pa=0x0000000087f47000 V R W
      3: pte=0x0000000021fd18d7 va=0x0000000000003000 pa=0x0000000087f46000 V R W U
      5: pte=0x0000000021fd3c1f va=0x0000000000005000 pa=0x0000000087f4f000 V R W X U
  255: pte=0x0000000021fd3401 va=0x0000003fc0000000 pa=0x0000000087f4d000 V
    511: pte=0x0000000021fd3001 va=0x0000003fffe00000 pa=0x0000000087f4c000 V
      509: pte=0x0000000021fdc413 va=0x0000003fffffd000 pa=0x0000000087f71000 V R U
      510: pte=0x0000000021fd78c7 va=0x0000003fffffe000 pa=0x0000000087f5e000 V R W
      511: pte=0x0000000020001c4b va=0x0000003ffffff000 pa=0x0000000080007000 V R X
# MADVISE Step3: after touching page1 & page3
page table 0x0000000087f4e000
  0: pte=0x0000000021fd2801 va=0x0000000000000000 pa=0x0000000087f4a000 V
    0: pte=0x0000000021fd2401 va=0x0000000000000000 pa=0x0000000087f49000 V
      0: pte=0x0000000021fd2c5b va=0x0000000000000000 pa=0x0000000087f4b000 V R X U
      1: pte=0x0000000021fd2017 va=0x0000000000001000 pa=0x0000000087f48000 V R W U
      2: pte=0x0000000021fd1c07 va=0x0000000000002000 pa=0x0000000087f47000 V R W
      3: pte=0x0000000021fd18d7 va=0x0000000000003000 pa=0x0000000087f46000 V R W U
      4: pte=0x0000000021fdc0df va=0x0000000000004000 pa=0x0000000087f70000 V R W X U
      5: pte=0x0000000021fd3c1f va=0x0000000000005000 pa=0x0000000087f4f000 V R W X U
      6: pte=0x0000000021fdb8df va=0x0000000000006000 pa=0x0000000087f6e000 V R W X U
  255: pte=0x0000000021fd3401 va=0x0000003fc0000000 pa=0x0000000087f4d000 V
    511: pte=0x0000000021fd3001 va=0x0000003fffe00000 pa=0x0000000087f4c000 V
      509: pte=0x0000000021fdc413 va=0x0000003fffffd000 pa=0x0000000087f71000 V R U
      510: pte=0x0000000021fd78c7 va=0x0000003fffffe000 pa=0x0000000087f5e000 V R W
      511: pte=0x0000000020001c4b va=0x0000003ffffff000 pa=0x0000000080007000 V R X
# MADVISE Step4: after DONTNEED page2
page table 0x0000000087f4e000
  0: pte=0x0000000021fd2801 va=0x0000000000000000 pa=0x0000000087f4a000 V
    0: pte=0x0000000021fd2401 va=0x0000000000000000 pa=0x0000000087f49000 V
      0: pte=0x0000000021fd2c5b va=0x0000000000000000 pa=0x0000000087f4b000 V R X U
      1: pte=0x0000000021fd2017 va=0x0000000000001000 pa=0x0000000087f48000 V R W U
      2: pte=0x0000000021fd1c07 va=0x0000000000002000 pa=0x0000000087f47000 V R W
      3: pte=0x0000000021fd18d7 va=0x0000000000003000 pa=0x0000000087f46000 V R W U
      4: pte=0x0000000021fdc0df va=0x0000000000004000 pa=0x0000000087f70000 V R W X U
      5: pte=0x000000000011621e va=0x0000000000005000 pa=0x0000000000458000 blockno=0x0000000000000458 R W X U S
      6: pte=0x0000000021fdb8df va=0x0000000000006000 pa=0x0000000087f6e000 V R W X U
  255: pte=0x0000000021fd3401 va=0x0000003fc0000000 pa=0x0000000087f4d000 V
    511: pte=0x0000000021fd3001 va=0x0000003fffe00000 pa=0x0000000087f4c000 V
      509: pte=0x0000000021fdc413 va=0x0000003fffffd000 pa=0x0000000087f71000 V R U
      510: pte=0x0000000021fd78c7 va=0x0000003fffffe000 pa=0x0000000087f5e000 V R W
      511: pte=0x0000000020001c4b va=0x0000003ffffff000 pa=0x0000000080007000 V R X
# MADVISE Step5: after DONTNEED all 3 pages
page table 0x0000000087f4e000
  0: pte=0x0000000021fd2801 va=0x0000000000000000 pa=0x0000000087f4a000 V
    0: pte=0x0000000021fd2401 va=0x0000000000000000 pa=0x0000000087f49000 V
      0: pte=0x0000000021fd2c5b va=0x0000000000000000 pa=0x0000000087f4b000 V R X U
      1: pte=0x0000000021fd2017 va=0x0000000000001000 pa=0x0000000087f48000 V R W U
      2: pte=0x0000000021fd1c07 va=0x0000000000002000 pa=0x0000000087f47000 V R W
      3: pte=0x0000000021fd18d7 va=0x0000000000003000 pa=0x0000000087f46000 V R W U
      4: pte=0x00000000001182de va=0x0000000000004000 pa=0x0000000000460000 blockno=0x0000000000000460 R W X U S
      5: pte=0x000000000011621e va=0x0000000000005000 pa=0x0000000000458000 blockno=0x0000000000000458 R W X U S
      6: pte=0x000000000011a2de va=0x0000000000006000 pa=0x0000000000468000 blockno=0x0000000000000468 R W X U S
  255: pte=0x0000000021fd3401 va=0x0000003fc0000000 pa=0x0000000087f4d000 V
    511: pte=0x0000000021fd3001 va=0x0000003fffe00000 pa=0x0000000087f4c000 V
      509: pte=0x0000000021fdc413 va=0x0000003fffffd000 pa=0x0000000087f71000 V R U
      510: pte=0x0000000021fd78c7 va=0x0000003fffffe000 pa=0x0000000087f5e000 V R W
      511: pte=0x0000000020001c4b va=0x0000003ffffff000 pa=0x0000000080007000 V R X
```

