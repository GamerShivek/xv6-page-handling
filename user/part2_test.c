#include "kernel/types.h"
#include "user/user.h"
#include "user/memstat.h"

#define PGSIZE 4096
#define NCHILDREN 4
#define MEM_PER_CHILD (20 * 1024 * 1024) // 20 MB

void print_memstat(const char* label) {
  struct proc_mem_stat stat;
  if (memstat(&stat) < 0) {
    printf("memstat failed\n");
    return;
  }
  printf("\n=== MEMSTAT %s (PID %d) ===\n", label, getpid());
  printf("PID: %d, Total: %d, Resident: %d, Swapped: %d, Next seq: %d\n",
         stat.pid, stat.num_pages_total, stat.num_resident_pages, 
         stat.num_swapped_pages, stat.next_fifo_seq);
}

// A simple function to touch every page in a memory region.
void touch_memory(char* mem, int size) {
  for (int i = 0; i < size; i += PGSIZE) {
    mem[i] = (char)i;
  }
}

int main() {
  printf("globalmemtest: starting to exhaust system memory...\n");
  print_memstat("PARENT START");

  for (int i = 0; i < NCHILDREN; i++) {
    int pid = fork();
    if (pid == 0) {
      // Child process
      printf("child %d: allocating %d bytes\n", getpid(), MEM_PER_CHILD);
      print_memstat("CHILD START");
      char* mem = sbrk(MEM_PER_CHILD);
      if (mem == (char*)-1) {
        printf("child %d: sbrk failed\n", getpid());
        exit(1);
      }
      print_memstat("AFTER SBRK");
      // This loop will trigger page faults and eventually eviction.
      touch_memory(mem, MEM_PER_CHILD);
      printf("child %d: finished touching memory\n", getpid());
      print_memstat("CHILD END");
      exit(0);
    } else if (pid < 0) {
      printf("fork failed\n");
    }
  }

  // Parent waits for all children to finish.
  for (int i = 0; i < NCHILDREN; i++) {
    wait(0);
  }

  printf("globalmemtest: finished successfully.\n");
  print_memstat("PARENT END");
  exit(0);
}