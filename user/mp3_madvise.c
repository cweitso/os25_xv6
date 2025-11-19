#include "kernel/types.h"
#include "kernel/stat.h"
#include "kernel/vm.h"
#include "user/user.h"

#define PGSIZE 4096

static void touch(char *va){ *va = 1; }

int main(int argc, char *argv[]){
  // Step1: allocate 3 pages lazily.
  char *base = sbrk(3*PGSIZE);
  if(base == (char*)-1){
    printf("sbrk failed\n");
    exit(1);
  }
  char *page1 = base;            // first new page
  char *page2 = base + PGSIZE;   // second new page
  char *page3 = base + 2*PGSIZE; // third new page

  printf("# MADVISE Step1: sbrk 3 pages\n");
  printf("# base_va=%p page1_va=%p page2_va=%p page3_va=%p\n", base, page1, page2, page3);
  vmprint();

  // Step2: request WILLNEED for page2 (should bring it into memory).
  if(madvise(page2, PGSIZE, MADV_WILLNEED) != 0){
    printf("madvise WILLNEED failed\n");
    exit(1);
  }
  printf("# MADVISE Step2: after WILLNEED page2\n");
  vmprint();

  // Step3: touch page1 & page3 to fault them in.
  touch(page1);
  touch(page3);
  printf("# MADVISE Step3: after touching page1 & page3\n");
  vmprint();

  // Step4: swap out page2 only.
  if(madvise(page2, PGSIZE, MADV_DONTNEED) != 0){
    printf("madvise DONTNEED (page2) failed\n");
    exit(1);
  }
  printf("# MADVISE Step4: after DONTNEED page2\n");
  vmprint();

  // Step5: swap out all three pages in one call.
  if(madvise(page1, 3*PGSIZE, MADV_DONTNEED) != 0){
    printf("madvise DONTNEED (all) failed\n");
    exit(1);
  }
  printf("# MADVISE Step5: after DONTNEED all 3 pages\n");
  vmprint();

  exit(0);
}
