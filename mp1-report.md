## 1. Add a new system call: trace:
- hint1: add in MakeFile UPROGS ln191
    - result: 
make不起來
![image](https://hackmd.io/_uploads/rynUOfn5eg.png)

- hint2: 
    - add in user/user.h ln25: int trace(int);
    - add in user/usys.pl ln39: entry("trace");
    - add in kernel/syscall.h ln 23: #define SYS_trace 22
    - result: 
makefile成功make起來，執行trace 32 grep hello README之後，會有下面的錯誤(和hint描述相同)
思考: 這裡為止，應該將user space會用到的system call interface都做完了，但是kenrel space還沒實作
![image](https://hackmd.io/_uploads/ByxqZcf39xg.png)
    - trace: kernel/syscall.c ln132 syscall(), ln143 printf("%d %s: unknown sys call %d\n",
condition: ln138 if(num > 0 && num < NELEM(syscalls) && syscalls[num])
- hint3:
    - kernel/proc.h ln107 新增tracemask變數，記錄input
    - kernel/sysproc.c ln95-103, 用a0輸入，存到tracemask
- hint4:
    - 續上步，return 0/1 kernel/sysproc.c ln95
    - 已知在kerenl/syscall.c syscall()會把syscall的回傳值存到a0
    - ==TODO: 這一步，怎樣是失敗的條件? 亂打指令也不會到trace.c那邊回傳負值==

- hint5:
    - kernel/proc.c ln305 從parent，繼承tracemask給child

- hint6:
    - kernel/syscall.c ln133-157新增syscall的對應字串名稱
    - kernel/syscall.c ln175 如果符合tracemask，就輸出訊息
    - 推測: 最終的輸出kernel/syscall.c ln175 第一個數字是pid, 再來是syscall name, 第三個數字是return value(a0)
    - fail:
![image](https://hackmd.io/_uploads/rJxiNr69ee.png)
reason: argv[0] = exec


探討問題: 
- grep為何會return遞減?
    - ans: user/grep.c會用while逐步呼叫read syscall
    - grep()比較時，會使用char[1024]的buffer，但不是每次都會將buffer清空，因此buffer裡若還有東西，下次讀取的長度就會較短
kernel/sysfile.c ln69 sys_read(),ln79 return fileread
kernel/file.c ln107 fileread(), ln115 r = piperead()
kernel/pipe.c return i (i<n)
- kernel/proc.c 為何把tracemask的繼承放在那裡，而不放在lock之後
- hint3的 ==The functions to retrieve system call arguments from user space are in kernel/syscall.c, and you can see examples of their use in kernel/sysproc.c== 這代表要用argint來取得a0嗎? 能否直接用指標呢? 二者有什麼區別?
- trace step2: 如何從ecall跳到uservec?? 這裡是硬體執行嗎?
ans: 是的。
guidebook 4.1(p44) When it needs to force a trap, the RISC-V hardware does the following ...
最重要的步驟: 儲存register, 切換pc至stvec 
step 6. set the mode to supervisor(應該是kernel mode)
昨天的comment推測錯了，那邊是判斷呼叫trap的program是什麼模式，其會儲存在sstatus的SPP bit (也很明顯地，這之後執行的都在kernel/* 之下)

guidebook 4.3(p47) ... since the C calling convention
on RISC-V places return values in a0


bonus: 參考public test，可以用usertests.c裡面的function直接叫，重點是要寫判斷式

### trace code (trace command)


1. `user/trace.c/trace()`
    ```
    ln17:
    trace() # sys call
    ```
2. `user/usys.S/trace` 
    ```
    ln108:
    trace: # case trace
     li a7, SYS_trace #set a7 register as SYS_trace (1<<22)
     ecall #system call
     ret #return
    ```
3. `kernel/trampoline.S/uservec`
    ```
    ln97
    # jump to usertrap(), which does not return
    jr t0
    ```
    stvec register指向trap handler address 
    stvec指向user page table之下的TRAMPOLINE，這是一塊user/kernel page table都有，位址相同、內容相同的handler code，這部分的code就是uservec
    
4. `kernel/trap.c/usertrap()`
    ```
    ln47
    w_stvec((uint64)kernelvec); # 切換至kernel mode
    ln67
    syscall()
5. `kernel/syscall.c/syscall()`
6. `kernel/sysfile.c/sys_read()`


## 2. Add a new system call: sysinfo
