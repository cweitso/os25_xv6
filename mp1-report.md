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

## Trace Code

```
User program: sysinfo(&info)
     ↓
user/usys.S (system call stub)
     ↓
kernel/trampoline.S/uservec (trap handler)
     ↓
kernel/trap.c/usertrap() (trap processing)
     ↓
kernel/syscall.c/syscall() (system call dispatcher)
     ↓
kernel/sysproc.c/sys_sysinfo() (our implementation)
     ↓
freemem() ────→ Traverse free memory linked list
     ↓
nproc() ──────→ Traverse process array
     ↓
copyout() ────→ Copy data to user space

```

## Implementation Steps

### Step 1: Modify Makefile

### **[Hint 1][Hint 2] Add test program to `UPROGS`:**

```makefile
UPROGS=\\
	...
	$U/_sysinfotest\\
	...
```

**Expected Result**: Running `make qemu` will fail because `user/sysinfotest.c` cannot compile yet.

---

### Step 2: Review kernel/sysinfo.h

### **Confirm the structure definition (already predefined):**

```c
struct sysinfo {
  uint64 freemem;   // bytes of free memory
  uint64 nproc;     // number of processes with state != UNUSED
};
```

---

### Step 3: Add System Call Infrastructure

### **[Hint 2][Hint 3] Modify user/user.h**

```c
// Forward declare structure and add function prototype
struct sysinfo;
int sysinfo(struct sysinfo *);
```

**Expected Result**: Running `sysinfotest` will fail because the system call isn't implemented in the kernel yet.

### **Modify user/usys.pl**

```perl
# Add sysinfo stub
entry("sysinfo");
```

### **Modify kernel/syscall.h**

```c
// Add system call number
// Choose an unused number after trace 22
#define SYS_sysinfo 23
```

### **[Hint 6] Modify kernel/syscall.c**

```c
// Add prototypes for the functions that handle system calls
extern uint64 sys_sysinfo(void);

// Add to syscalls array
static uint64 (*syscalls[])(void) = {
    ...
    [SYS_sysinfo] sys_sysinfo,
    ...
};

// If trace feature exists, also add to name array
static char *syscalls_name[] = {
    ...
    [SYS_sysinfo] "sysinfo",
    ...
};
```

---

### Step 4: Implement Helper Functions

### **[Hint 7] Add freemem() function in kernel/kalloc.c**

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

  // DEBUG OUTPUT (remove in final version)
  printf("freemem: free_pages=%d, total_bytes=%d\\n",
          free_pages, free_pages * PGSIZE);

  return free_pages * PGSIZE; // 4096 bytes per page
}
```

**Detailed Explanation:**

xv6 uses a free list to manage unused memory pages:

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

**Memory linked list diagram:**

```
kmem.freelist → [Page1] → [Page2] → [Page3] → NULL
                 next      next      next
```

### **[Hint 8]** Add nproc() function in kernel/proc.c

```c
// Calculate number of non-unused processes
uint64
nproc(void) // number of process
{
  struct proc *p; // Pointer to traverse process array
  uint64 count = 0; // Counter for active processes

  // NPROC = 64, maximum 64 processes
  // Ensure p is still within array bounds
  for(p = proc; p < &proc[NPROC]; p++) {
    acquire(&p->lock);
    if(p->state != UNUSED) {
      count++;
    }
    release(&p->lock);
  }

  return count;
}
```

**Memory layout:**

```
proc[0]  proc[1]  proc[2]  ...  proc[63]  proc[64]
  ↑                               ↑         ↑
 proc                         &proc[63]  &proc[NPROC]
```

---

### Step 5: Declare Functions in kernel/defs.h

### **[Hint 9]**

```c
// kalloc.c
uint64          freemem(void);  // New added
// proc.c
uint64          nproc(void);    // New added
// syscall.c
int             argaddr(int, uint64 *); // Fix: change from void to int
```

---

### Step 6: Check argaddr Implementation in syscall.c

```c
void
argaddr(int n, uint64 *ip)
{
  *ip = argraw(n);
}
```

---

### Step 7: Implement sys_sysinfo Function

### **[Hint 4][Hint 5]** Add includes to kernel/sysproc.c

```c
#include "types.h"
#include "riscv.h"
#include "defs.h"
#include "param.h"
#include "memlayout.h"
#include "spinlock.h"
#include "proc.h"
#include "sysinfo.h"  // Important: include sysinfo.h
```

### Implement the system call

```c
// Needs to copy a struct sysinfo back to user space
uint64
sys_sysinfo(void)
{
  uint64 addr;
  struct sysinfo info;
  struct proc *p = myproc();

  // Get userspace pointer
  argaddr(0, &addr); 

  // Collect sysinfo
  info.freemem = freemem(); // call kalloc.c function
  info.nproc = nproc(); // call proc.c function

  // Copyout the struct to userspace
  if(copyout(p->pagetable, addr, (char *)&info, sizeof(info)) < 0)
    return -1;

  return 0;
}
```

**Detailed Explanation:**

**Function execution flow:**

1. **`argaddr(0, &addr)`**: Get the 0th parameter (user-passed pointer), store address in `addr` variable
2. **`info.freemem = freemem()`**: Call memory statistics function
3. **`info.nproc = nproc()`**: Call process statistics function
4. **`copyout()`**: Copy data from kernel space to user space
    - `p->pagetable`: Current process's page table
    - `addr`: Target address in user space
    - `(char *)&info`: Source data in kernel space
    - `sizeof(info)`: Size of data to copy

**Memory operation diagram:**

```
Kernel Space:                     User Space:
┌─────────────────┐           ┌─────────────────┐
│  struct sysinfo │           │  struct sysinfo │
│      info       │ copyout() │   (user's)      │
│  freemem: 8192  │  ──────→  │  freemem: 8192  │
│  nproc: 5       │           │  nproc: 5       │
└─────────────────┘           └─────────────────┘
        ↑                              ↑
Kernel space variable         User-passed address
```

## Compilation and Testing

### Build and Run

```bash
make clean
make qemu
```

### Run Tests in xv6

```bash
sysinfotest
```

## Test Program Analysis

The `sysinfotest.c` program performs three main tests:

**1. `testcall()` - Basic Call Test**

- Test normal `sysinfo()` call functionality
- Test error handling for invalid parameters
- Verify system call returns expected values

**2. `testmem()` - Memory Test**

- Use `countfree()` to exhaust all available memory
- Verify `sysinfo()` returns 0 when memory is exhausted
- Test impact of memory allocation/deallocation on statistics
- Ensure memory counting is accurate

**3. `testproc()` - Process Count Test**

- Test impact of `fork()` on process count
- Verify correct process count after child process ends
- Ensure process counting handles process lifecycle correctly