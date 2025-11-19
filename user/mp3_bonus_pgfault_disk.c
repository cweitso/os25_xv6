#include "kernel/types.h"
#include "kernel/stat.h"
#include "kernel/vm.h"
#include "user/user.h"

// Simplified paging test:
// 1) Allocate exactly one page via sbrk.
// 2) Print target VA and page table (no mapping yet if lazy alloc).
// 3) Fault it in by touching base.
// 4) Swap it out with MADV_DONTNEED.
// 5) Fault it back in by touching base again.
// Each stage prints a marker for the Python grader.

#define PGSIZE 4096

static void touch(char *va) { *va = 1; }

int main(int argc, char *argv[]) {
  // Step 1: allocate one page
  char *base = sbrk(PGSIZE);
  if (base == (char*)-1) {
    printf("sbrk failed\n");
    exit(1);
  }
  printf("# Step1: post-sbrk (no mapping yet)\n");
  printf("# target_va=%p\n", base);
  vmprint();

  // Step 2: trigger page fault (lazy allocation)
  touch(base);
  printf("# Step2: after page fault\n");
  vmprint();

  // Step 3: swap that page to disk
  if (madvise(base, PGSIZE, MADV_DONTNEED) != 0) {
    printf("madvise DONTNEED failed\n");
    exit(1);
  }
  printf("# Step3: swapped out\n");
  vmprint();

  // Step 4: trigger fault on swapped page (bring back)
  touch(base);
  printf("# Step4: after swap-in fault\n");
  vmprint();

  exit(0);
}
