// clang-format off
#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"
// clang-format on

#define NULL 0
#define NPROCS 2

// All processes in L1 queue (100-149)
int priorities[NPROCS] = {
    100,  // Process 0
    49,  // Process 1
};

// Different number of bursts for each process
int bursts[NPROCS] = {
    2,
    3,
};

// Different multipliers of bursts for each process
int multiplier[NPROCS] = {
    200000,  // Long burst
    1,   // Medium burst
};

int main(int argc, char *argv[]) {
  if (argc != 2) {
    fprintf(2, "Usage: mp2-psjf <workload>\n");
    exit(1);
  }
  int i, cid;
  int pids[NPROCS];
  int workload = 1; // manully set here

  cid = -1;
  for (i = 0; i < NPROCS; i++) {
    pids[i] = priorfork(priorities[i], 1);
    if (pids[i] < 0) {
      fprintf(2, "priorfork failed\n");
      exit(1);
    } else if (pids[i] == 0) {
      cid = i;
      break;
    }
  }

  if (cid == -1) {
    // Parent
    for (i = 0; i < NPROCS; i++) {
      wait(NULL);
    }
    proclog(-1);
  } else {
    // Child
    for (i = 0; i < bursts[cid]; i++) {
      // Each process does multiple short bursts
      simulate_work(workload * multiplier[cid]);  // Simulate some work
      proclog(i);
      
      if(i == 0)sleep(1);
    }
  }

  exit(0);
}
