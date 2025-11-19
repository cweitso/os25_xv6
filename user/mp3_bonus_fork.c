#include "kernel/types.h"
#include "kernel/stat.h"
#include "kernel/memlayout.h"
#include "kernel/riscv.h"
#include "user/user.h"

int
main(int argc, char *argv[])
{
    printf("fork test starting\n");

    int parent_pid = getpid(); // 通過 sys call 獲取到的 PID
    int parent_upid = ugetpid(); // 通過 read-only page 獲取到的 PID

    // 檢查父的 PID 是否一致
    if (parent_pid != parent_upid) {
        printf("parent PID mismatch: getpid=%d, ugetpid=%d\n",
               parent_pid, parent_upid);
        exit(1);
    }

    printf("parent pid: %d\n", parent_pid);

    int pid = fork();

    if (pid < 0) {
        printf("fork failed\n");
        exit(1);
    }

    if (pid == 0) {
        // 子
        int child_pid = getpid();
        int child_upid = ugetpid();

        printf("child pid: %d\n", child_pid);

        // 檢查子的 PID 是否一致
        if (child_pid != child_upid) {
            printf("child PID mismatch: getpid=%d, ugetpid=%d\n",
                   child_pid, child_upid);
            exit(1);
        }

        // 確保子 PID 與父不同
        if (child_pid == parent_pid) {
            printf("child has same PID as parent\n");
            exit(1);
        }

        // 確保子讀到的是自己的 PID，而不是父的
        if (child_upid == parent_pid) {
            printf("child read-only page contains parent PID\n");
            exit(1);
        }

        exit(0);
    } else {
        // 父
        wait(0);

        // 檢查父的 PID 沒有改變
        int parent_pid_after = getpid();
        int parent_upid_after = ugetpid();

        if (parent_pid != parent_pid_after || parent_upid != parent_upid_after) {
            printf("parent PID changed after fork\n");
            exit(1);
        }

        printf("fork test: OK\n");
    }

    exit(0);
}
