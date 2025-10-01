# 0. HackMD 好讀版
- https://hackmd.io/@vZqnCH5XSfuyJq7HI9L15g/S1e1pQ42xl

# 1. Add a new system call: trace:

### implementation step: 
- hint1: add $U/_trace to UPROGS in MakeFile ln191
    - result: 
make不起來
![image alt](https://i.ibb.co/5zg9FKv/upload-99a9308a5262c076bf5f5f0c017de50f.png)

- hint2: 
    - add in user/user.h ln25: int trace(int);
    - add in user/usys.pl ln39: entry("trace");
    - add in kernel/syscall.h ln 23: #define SYS_trace 22
    - result: 
makefile成功make起來，執行trace 32 grep hello README之後，會有下面的錯誤(和hint描述相同)
解釋: 已將user space會用到的system call interface都做完了，但是kenrel space還沒實作而導致。此處執行到kernel/syscall.c/syscall(), ln180 printf("%d %s: unknown sys call %d\n", p->pid, p->name, num);
![image](https://i.ibb.co/KpbSscqy/upload-bd12a4d81b1c00fd3d5a50c92d9d600e.png)

- hint3:
    - kernel/proc.h ln107 新增tracemask變數，記錄input
    - kernel/sysproc.c/sys_trace() ln95-103, 用a0輸入，存到tracemask
`kernel/sysproc.c/sys_trace`
```c
ln95
uint64
sys_trace()
{
  int n;
  argint(0, &n);

  if(n < 0)return -1;
  myproc()->tracemask = n;
  return 0;
}
```
這裡就是trace syscall的最終實作，實作的目標就是把一開始輸入的參數，設定到這個process的trapframe的tracemask上(簡單說就是讓process，多一個變數可以去查，他一開始到底設定了什麼tracemask。而tracemask就代表我們想要trace什麼樣的syscall)
值得注意的是argint(0, &n);對於讀取第0個輸入參數，另一個寫法是n = myproc()->trapframe->a0;
kernel/sysproc.c的其他函式多採用前者，我們查閱資料後，推論argint(k, &temp)應該是用於取得第k個輸入參數的方法，這個方法提供了一個抽象層，讓開發者可以直接使用這個函式。
潛在的問題是，第0個參數是否一定存在a0 register，還有若去存取第2,3,4...個參數，可能會要額外的方法去處理。因此用argint可以多一層抽象，讓開發者有更多的彈性。也就是在kernel code的大多時候，使用argint存取，若硬體的register有所更動，只要對argint一個函式進行修改，即可讓所有的程式繼續work

- hint4:
    - 續上步，0/1 kernel/sysproc.c/sys_trace() ln95 若argint回傳報錯，也在這邊回傳錯誤-1
    > 補充: 在kerenl/syscall.c syscall()會把syscall的回傳值存到a0

- hint5:
    - kernel/proc.c/fork() ln305 從parent，繼承tracemask給child

- hint6:
    - kernel/syscall.c ln133-157新增syscall的對應字串名稱
    - kernel/syscall.c/syscall() ln175 如果符合tracemask，就輸出訊息
    - 依照spec的範例推測: 最終的輸出格式，第一個數字是pid, 再來是syscall name, 第三個數字是return value(a0)



### trace code (trace command)


1. `user/trace.c/trace()`
    ```
    ln17:
    trace() # 呼叫trace
    ```
2. `user/usys.S/trace` 
    ```
    ln108:
    trace:
     li a7, SYS_trace
     ecall
     ret #return
    ```
    先將a7 register設為SYS_trace (1<<22)
    再進行ecall，也就是sys call的組語
    這裡呼叫sys call之後，會觸發trap，由CPU接手
    參見guidebook 4.1(p44), CPU會做:
    
    1. 判斷是否為device interrupt, 若是，且sstatus的SIE bit=0，則跳過以下所有步驟(見補充sstatus)
    2. disable interrupt (sstatus clear SIE bit)
    3. copy pc(program counter)至sepc。每次trap之後都會把原先process的pc存在這裡，以便handle後能繼續執行
    4. 將目前的模式(user or supervisor)儲存在sstatus，完成handle後才知道要切回哪種
    5. 設定scause，代表trap的原因
    6. 切換至kernel mode
    7. 複製stvec至pc，那stvec存了什麼?在下面的step3會再解釋
    8. 開始在pc(stvec的值)執行

    > 補充sstatus: sstatus register中的SIE bit若為0 (clear) 代表device interrupt disabled

3. `kernel/trampoline.S/uservec`
    ```
    ln97
    # jump to usertrap(), which does not return
    jr t0
    ```
    stvec register指向trap handler address，這是一塊user/kernel page table都有，位址相同、內容相同的handler code，這部分的code就是uservec。在user/kernel位址相同的話，代表切換模式後可以繼續使用同樣的位址空間
    uservec從22行到98行，將user program的register存至trapframe, 再fetch kernel page table
    
4. `kernel/trap.c/usertrap()`
    ```
    ln67 syscall()
    ```
    這裡將pc, sepc存起來
5. `kernel/syscall.c/syscall()`
    ```c
    ln 104 extern uint64 sys_trace(void);
    ln 130 [SYS_trace]   sys_trace,
    ln 160
    void
    syscall(void)
    {
      int num;
      struct proc *p = myproc();

      num = p->trapframe->a7;
      if(num > 0 && num < NELEM(syscalls) && syscalls[num]) {
        // Use num to lookup the system call function for num, call it,
        // and store its return value in p->trapframe->a0
        p->trapframe->a0 = syscalls[num](); # 這裡呼叫前面ln104,ln130
        ...以下省略
    ```
    任何一種syscall都會來到這裡，並依照syscall num(儲存在a7)，來決定接著要呼叫哪一個syscall。這裡的實作採用array mapping，例如這裡syscall num是22，就呼叫對應的sys_trace()
    
6. `kernel/sysproc.c/sys_trace()`
    ```c
    ln95
    uint64
    sys_trace()
    {
      int n;
      argint(0, &n);
      
      if(n < 0)return -1;
      myproc()->tracemask = n;
      return 0;
    }
    ```
    將input parameter的第0個，存在process table的tracemask下

7. `user/trace.c/exec()`
    ```c
      exec(nargv[0], nargv);
    ```
    trace syscall完成後，trace的指令還沒完成。以`trace 32 grep hello README`為例，這裡trace 32完成後，`grep hello README`會再呼叫exec syscall。和trace syscall相同，從user space呼叫後，會經過前述的2~5步，分別是:
    - user/usys.S/exec # 觸發ecall，由cpu接手
    - kernel/trampoline.S/uservec # cpu跳到這裡的記憶體位置，register儲存等處理
    - kernel/trap.c/usertrap()
    - kernel/syscall.c/syscall() # 所有的syscall都會在這邊處理，並呼叫對應的
    
8. `kernel/exec.c/exec()`
    這裡就是exec syscall 實作

# 2. Add a new system call: sysinfo

## Implementation - sysinfo

## Step 1: Implement Hints

### Hint 1: 修改 Makefile

#### 把 $U/_sysinfotest 加進 UPROGS

```makefile
UPROGS=\
	...
	$U/_sysinfotest\
	...
```

執行 make qemu 會失敗，因為 user/sysinfotest.c 還無法編譯

### Hint 2: 建立 sysinfo system call infrastructure

#### 2-1. 修改 user/user.h

```c
struct sysinfo;
int sysinfo(struct sysinfo *);
```

#### **2-2. 修改 user/usys.pl**

```perl
# Add sysinfo stub
entry("sysinfo");
```

#### **2-3. 修改 kernel/syscall.h**

```c
// Add system call number
// Choose an unused number after trace 22
#define SYS_sysinfo 23
```

#### **2-4. 修改 kernel/syscall.c**

```c
// Add to handle system calls
extern uint64 sys_sysinfo(void);

// Add to syscalls array
static uint64 (*syscalls[])(void) = {
    // ...
    [SYS_sysinfo] sys_sysinfo,
    // ...
};
```

### Hint 3: 執行 sysinfotest.c

執行會失敗，因為 kernel 裡根本還沒實作這個 system call

### Hint 4: 使用 copyout() 將結構體複製回使用者空間

#### 4-1. 參考 sys_fstat() (kernel/sysfile.c) + filestat() (kernel/file.c) 模式

```c
// kernel/sysfile.c
uint64 sys_fstat(void) {
    uint64 st; // Store user space address value
    argaddr(1, &st); // Get user space address
    return filestat(f, st); // Forawrd to filestat
}

// kernel/file.c
int filestat(struct file *f, uint64 addr) {
    struct stat st;
    stati(f->ip, &st); // Fill file information
    // Use copyout to transfer data
    copyout(p->pagetable, addr, (char *)&st, sizeof(st));
}
```

#### 4-2. copyout() (kernel/vm.c) 的定義如下

```c
// Copy from kernel to user.
// Copy len bytes from src to virtual address dstva in a given page table.
// Return 0 on success, -1 on error.
int
copyout(pagetable_t pagetable, uint64 dstva, char *src, uint64 len)
{
    // ...
}
```

#### 4-3. 因此 kernel/sysproc.c/sys_sysinfo() 的實作如下

```c
uint64
sys_sysinfo(void)
{
  uint64 addr; // Store user space address value
  struct sysinfo info; 
  struct proc *p = myproc();

  argaddr(0, &addr); // Get user space address
  
  // Fill required system information
  info.freemem = freemem();
  info.nproc = nproc(); 

  // Transfer data to user space
  if(copyout(p->pagetable, addr, (char *)&info, sizeof(info)) < 0)
      return -1; 
  
  return 0; 
}
```

**補充：**

- p->pagetable: 當前 process 的 page table，用來作位址轉換
- addr: user space 的目標虛擬位址
- &info: kernel space 來源資料的位址
- sizeof(info): 確保複製正確的資料大小

### Hint 5: 確保 sysinfo 運行順利的回傳機制設定

#### 承 4-3

### Hint 6: 確保 sysinfo 能被 trace 追蹤

#### **修改 kernel/syscall.c**

```c
// Important step for the trace system call to trace
static char *syscalls_name[] = {
    // ...
    [SYS_sysinfo] "sysinfo",
    // ...
};
```
再來利用 ```trace 8388608 sysinfotest``` 去驗證（因為 8388608 是 2^23，所以可以跟 sysinfo 的 1<<23，再 and 完之後的值得 != 0，因此會執行，結果如下：

```bash
$ trace 8388608 sysinfotest
sysinfotest: start
3: syscall sysinfo -> 0
3: syscall sysinfo -> -1
3: syscall sysinfo -> 0
3: syscall sysinfo -> 0
3: syscall sysinfo -> 0
3: syscall sysinfo -> 0
3: syscall sysinfo -> 0
4: syscall sysinfo -> 0
3: syscall sysinfo -> 0
sysinfotest: O
```

### Hint 7: 在 kernel/kalloc.c 中加入 freemem() function

#### 實作 freemem() 與 nproc() function

**前情提要：** 其實程式碼中早已在 kernel/sysinfo.h 定義了 struct sysinfo，其中包含 freemem 和 nproc ，而我們需要實作對應的 freemem() 和 nproc() 函數來取得這些值

```c
struct sysinfo {
  uint64 freemem;   // amount of free memory (bytes)
  uint64 nproc;     // number of process (with state "not" UNUSED)
};
```

```c
// Calculate unused memory
uint64
freemem(void)
{
  struct run *r;
  uint64 free_pages = 0;

  acquire(&kmem.lock);
  r = kmem.freelist; // start from the first unused page
  while(r) {
    free_pages++;
    r = r->next;
  }
  release(&kmem.lock);

  // DEBUG OUTPUT (will remove in final version)
  // printf("freemem: free_pages=%d, total_bytes=%d\\\\n",
          // free_pages, free_pages * PGSIZE);

  return free_pages * PGSIZE; // 4096 bytes per page
}

```

**補充：** xv6 使用 freelist 來管理未使用的記憶體頁面

```c
// kernel/kalloc.c

// line 21
struct {
  struct spinlock lock;
  struct run *freelist;  // Points to first free page
} kmem;

// line 17
struct run {
  struct run *next;  // Points to next free page
};

```

### Hint 8: 在 kernel/proc.c 中加入 nproc() function

```c
// Calculate number of non-unused processes
uint64
nproc(void) // number of process
{
  struct proc *p; // Pointer to traverse process array
  uint64 count = 0; // Counter for active processes

  // NPROC = 64, maximum 64 processes
  // Ensure p is within array bounds
  for(p = proc; p < &proc[NPROC]; p++) {
    acquire(&p->lock);
    if(p->state != UNUSED) {
      count++;
    }
    release(&p->lock);
  }
  // DEBUG OUTPUT (will remove in final version)
  // printf("nproc: active_processes=%d\\n", count);

  return count;
}

```

### Hint 9: 在 kernel/defs.h 中 declare 以上兩個新 functions

```c
// kalloc.c
uint64          freemem(void);  
// proc.c
uint64          nproc(void);   
```

## Step 2: Correct Details

### kernel/sysproc.c/sys_sysinfo() 需要使用 struct sysinfo 這個 DS

因此要把 #include "sysinfo.h" 定義在 sysproc.c 的開頭當中，讓編譯器知道這個結構的定義

```c
// kernel/sysproc.c
#include "sysinfo.h"
```

## Step 3: Compilation and Testing

### Build and Run

```bash
make clean
make qemu
```

### Run Tests in xv6

```bash
sysinfotest
```

### Result

<a href="https://ibb.co/7JN13JJ8"><img src="https://i.ibb.co/qMFrHMMX/2025-09-19-1-59-21.png" alt="2025-09-19-1-59-21" border="0"></a>

## Step 4: Test Program Analysis

### sysinfotest 主程式到底在做些什麼？

#### 主程式 main

```c
int
main(int argc, char *argv[])
{
  printf("sysinfotest: start\n");
  testcall();
  testmem();
  testproc();
  printf("sysinfotest: OK\n");
  exit(0);
}
```

main() 按順序執行三個測試階段，模擬完整的 system call 的 test flow

1. 基本功能測試
2. 驗證記憶體統計準確性
3. 檢查程序數量計算

所有測試通過後輸出 OK ，任何一個階段失敗都會導致程式停下來

#### sinfo

```c
void
sinfo(struct sysinfo *info) {
  if (sysinfo(info) < 0) {
    printf("FAIL: sysinfo failed");
    exit(1);
  }
}
```

sinfo() 是包裝函數，簡化錯誤處理，因此呼叫 sysinfo()，返回值 < 0 就印錯誤並 exit

#### testcall()

```c
void
testcall() {
  struct sysinfo info;
  
  if (sysinfo(&info) < 0) {
    printf("FAIL: sysinfo failed\n");
    exit(1);
  }

  if (sysinfo((struct sysinfo *) 0xeaeb0b5b00002f5e) !=  0xffffffffffffffff) {
    printf("FAIL: sysinfo succeeded with bad argument\n");
    exit(1);
  }
}
```

testcall() 測試參數驗證

測試兩種情況：正常呼叫傳入有效指標應該成功（return 0），傳入無效位址 0xeaeb0b5b00002f5e 應失敗（return -1）

#### testmem()

```c
void
testmem() {
  struct sysinfo info;
  uint64 n = countfree();
  
  sinfo(&info);

  if (info.freemem!= n) {
    printf("FAIL: free mem %d (bytes) instead of %d\n", info.freemem, n);
    exit(1);
  }
  
  if((uint64)sbrk(PGSIZE) == 0xffffffffffffffff){
    printf("sbrk failed");
    exit(1);
  }

  sinfo(&info);
    
  if (info.freemem != n-PGSIZE) {
    printf("FAIL: free mem %d (bytes) instead of %d\n", n-PGSIZE, info.freemem);
    exit(1);
  }
  
  if((uint64)sbrk(-PGSIZE) == 0xffffffffffffffff){
    printf("sbrk failed");
    exit(1);
  }

  sinfo(&info);
    
  if (info.freemem != n) {
    printf("FAIL: free mem %d (bytes) instead of %d\n", n, info.freemem);
    exit(1);
  }
}
```

testmem() 測 freemem 準不準

1. 透過 countfree() 計算可用記憶體當基準
2. 呼叫 sysinfo() 檢查 return 的空閒記憶體是否與原先基準一致
3. 分配一個頁面 (sbrk(PGSIZE)) 並檢查空閒記憶體應減少一個頁面
4. 釋放記憶體 (sbrk(-PGSIZE)) 並檢查空閒記憶體應恢復原來的值

#### testproc()

```c
void testproc() {
  struct sysinfo info;
  uint64 nproc;
  int status;
  int pid;
  
  sinfo(&info);
  nproc = info.nproc;

  pid = fork();
  if(pid < 0){
    printf("sysinfotest: fork failed\n");
    exit(1);
  }
  if(pid == 0){
    sinfo(&info);
    if(info.nproc != nproc+1) {
      printf("sysinfotest: FAIL nproc is %d instead of %d\n", info.nproc, nproc+1);
      exit(1);
    }
    exit(0);
  }
  wait(&status);
  sinfo(&info);
  if(info.nproc != nproc) {
      printf("sysinfotest: FAIL nproc is %d instead of %d\n", info.nproc, nproc);
      exit(1);
  }
}
```

testproc() 測 fork 前後 nproc 的變化

1. 記當前 process 數量作為基準 (fork 動作前作為基準)
2. fork 後子程序中 nproc 應該 +1
3. 子程序結束後，父程序等待子程序完成 wait()
4. 檢查程序數量是否回到原始值 (子程序掛了要恢復)

---

## Trace Code - sysinfo

## Part 1. `user/sysinfotest.c/main()`

### 假設所有 user/kernel 的 system call 參數都已定義好

**定義與編譯順序：**

1. 更新 Makefile，把 $U/_sysinfotest 加進 UPROGS
2. 定義介面跟號碼 (user.h, usys.pl, syscall.h)
3. make ⇒ 自動生成 usys.S (編譯會失敗，因為 kernel 還沒實作)
4. 實作 kernel 的部分 (syscall.c, sysproc.c, kalloc.c, proc.c, defs.h)
5. make ⇒ 編譯成功
6. sysinfotest ⇒ 測試功能

## Part 2. `user/usys.S/sysinfo`

### 從編譯到 sysinfo ecall 指令生成

**2-1. 如何從 make qemu 到生成可執行檔**

```
make qemu
-> 編譯階段： Makefile -> usys.pl -> usys.S -> usys.o -> link 成 binary
-> 執行階段： sysinfotest 執行
```

**2-2. Makefile step: Perl 生成組合語言**

```makefile
$U/usys.S : $U/usys.pl
	perl $U/usys.pl > $U/usys.S
```

**2-3. usys.pl 的 entry("sysinfo") 生成 usys.S 的 sysinfo ecall**

```nasm
.global sysinfo            
sysinfo:                   
 li a7, SYS_sysinfo        
 ecall                     
 ret                       
```

p.s. ret 不負責模式切換，因為當執行到 ret 時，kernel 已經透過 sret (kernel/trampoline.S)切換回 user mode 了，因此 ret 只是一個普通的函數返回指令罷了

## Part 3. `kernel/trampoline.S/uservec`

### trap 處理與暫存器保存

**3-1. kernel mode 處理流程**

```mermaid
graph TD
    A[ecall 指令] --> B[trampoline.S/uservec]
    B --> C[保存暫存器到 trapframe]
    C --> D[trap.c/usertrap]
    D --> E[syscall.c/syscall]
    E --> F[sysproc.c/sys_sysinfo]
    F --> G[argaddr 取得 user 位址]
    G --> H[freemem 計算空閒記憶體]
    H --> I[nproc 計算程序數量]
    I --> J[copyout 複製到使用者空間]
    J --> K[返回 user mode]

```


**3-2.trapframe 暫存器保存與頁面表切換**
就是先把使用者的暫存器都存起來（特別是 a0 和 a7），然後換到 kernel 的 page table，再呼叫 usertrap

```nasm
uservec:
    csrw sscratch, a0        # Save user a0 (struct sysinfo address) in sscratch
    li a0, TRAPFRAME         # Load trapframe virtual address to a0
                             # a0 currently points to trapframe struct base

    sd a7, 168(a0)           # Store a7 (SYS_sysinfo 23) to trapframe->a7
    
    # Save the user a0 in p->trapframe->a0
    csrr t0, sscratch        # Get original a0 from sscratch
    sd t0, 112(a0)           # Store a0 to trapframe->a0
    
    # Fetch the kernel page table address, from p->trapframe->kernel_satp
    ld t1, 0(a0)

    # Wait for any previous memory operations to complete, so that
    # they use the user page table
    sfence.vma zero, zero

    # Switch to kernel page table
    csrw satp, t1

    # Flush now-stale user entries from the TLB
    sfence.vma zero, zero

    # Jump to usertrap()
    jr t0                    # t0 is now the address of usertrap()
``` 

## Part 4. `kernel/trap.c/usertrap()`

### 辨識 trap 類型並分派處理

**4-1. 檢查 trap 原因**

```c
void usertrap(void) {
    // ...

    // Check trap cause
    if(r_scause() == 8) {  // 8 is from user mode
        // Prepare for syscall handling
        p->trapframe->epc += 4;  // Move to next instruction

        intr_on();  // Enable interrupt

        syscall();  // Dispatch to syscall handler
    }
    // ...
}
```

## Part 5. `kernel/syscall.c/syscall()`

### 根據 system call number 分派到對應處理函數

**5-1. 取得 system call number (23) 並分派**

```c
void syscall(void) {
    int num;
    struct proc *p = myproc();

    num = p->trapframe->a7;  // num = 23

    if(num > 0 && num < NELEM(syscalls) && syscalls[num]) {
        p->trapframe->a0 = syscalls[num]();  // Call corresponding handler
    } else {
        printf("%d %s: unknown sys call %d\n",
                p->pid, p->name, num);
        p->trapframe->a0 = -1;
    }
}
```

## Part 6. `kernel/sysproc.c/sys_sysinfo()`

### 收集 system info 並複製回 user space

**6-1. 完整實作流程**

```c
uint64
sys_sysinfo(void)
{
  uint64 addr; // Store user space address value
  struct sysinfo info; 
  struct proc *p = myproc();

  argaddr(0, &addr); // Get user space address
  
  // Fill required system information
  info.freemem = freemem();
  info.nproc = nproc(); 

  // Transfer data to user space
  if(copyout(p->pagetable, addr, (char *)&info, sizeof(info)) < 0)
      return -1; 
  
  return 0; 
}
```

# 3. Bonus

### `test_trace_trace()`: 
測試trace重複呼叫下，對於tracemask的寫入狀況

```python
@test(5, "trace trace trace")
def test_trace_trace():
    r.run_qemu(shell_script([
        'trace 2147483647 trace 2147483647 trace 32 grep hello README'
    ]))
    r.match('^\\d+: syscall trace -> 0')
    r.match('^\\d+: syscall exec -> 7')
    r.match('^\\d+: syscall trace -> 0')
    r.match('^\\d+: syscall exec -> 5')
    r.match('^\\d+: syscall read -> 1023')
    r.match('^\\d+: syscall read -> 961')
    r.match('^\\d+: syscall read -> 321')
    r.match('^\\d+: syscall read -> 0')
```



### `test_overflow()`
測試trace的輸入狀況，因為在user/trace.c, 對於輸入的檢查有`if(argc < 3 || (argv[1][0] < '0' || argv[1][0] > '9'))`
還有`if (trace(atoi(argv[1])) < 0)`, 這裡輸入的argv[1]，如果是overflow的數字，就可以一路執行到kernel內的syscall
`kernel/sysproc.c/sys_trace()`
```c
argint(0, &n);
if(n < 0)return -1;
```
這裡如果沒有檢查<0, 就會將負值設為tracemask，對於後續的trace就會有錯(負數取bitwise and)

```python
@test(5, "trace overflow")
def test_overflow():
    r.run_qemu(shell_script([
        'trace 1023 trace 1000000000000000 grep hello README'
    ]))
    r.match('^\\d+: syscall exec -> 5')
    r.match('trace: trace failed')
```
