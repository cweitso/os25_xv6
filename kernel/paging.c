#include "param.h"
#include "types.h"
#include "memlayout.h"
#include "riscv.h"
#include "spinlock.h"
#include "defs.h"
#include "proc.h"

/* Page fault handler */
int handle_pgfault()
{
    /* Find the address that caused the fault */
    uint64 va = r_stval();
    // sz is the start address of page table that include va
    uint64 sz = PGROUNDDOWN(va);
    uvmalloc(myproc()->pagetable, sz, sz + PGSIZE, PTE_W | PTE_X);
    return 0;
}
