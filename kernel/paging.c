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
