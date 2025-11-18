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
int handle_pgfault(){
    uint64 va = r_stval();
    // sz is the start address of page table that include va
    uint64 sz = PGROUNDDOWN(va);
    uvmalloc(myproc()->pagetable, sz, sz + PGSIZE, PTE_W | PTE_X);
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