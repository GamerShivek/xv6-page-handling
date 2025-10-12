#include "kernel/types.h"
#include "user/user.h"
#include "user/memstat.h"

#define PGSIZE 4096
#define MAX_SWAP_PAGES 1024

// Allocate slightly more memory than the swap file can hold.
#define MEM_SIZE ((MAX_SWAP_PAGES + 50) * PGSIZE)

void print_memstat(const char* label) {
  struct proc_mem_stat stat;
  if (memstat(&stat) < 0) {
    printf("memstat failed\n");
    return;
  }
  printf("\n=== MEMSTAT %s ===\n", label);
  printf("PID: %d, Total: %d, Resident: %d, Swapped: %d, Next seq: %d\n",
         stat.pid, stat.num_pages_total, stat.num_resident_pages, 
         stat.num_swapped_pages, stat.next_fifo_seq);
}

int main()
{
  printf("swapfulltest: starting. This test should be killed by the kernel.\n");
  print_memstat("INITIAL");

  char *mem = sbrk(MEM_SIZE);
  if (mem == (char*)-1) {
    printf("swapfulltest: sbrk failed.\n");
    exit(1);
  }

  print_memstat("AFTER SBRK");
  printf("swapfulltest: writing to all pages to exhaust swap space...\n");
  
  for (int i = 0; i < MEM_SIZE; i += PGSIZE) {
    mem[i] = 'X';
    // Print memstat every 100 pages to track progress
    if ((i / PGSIZE) % 100 == 0) {
      printf("Written %d pages...\n", i / PGSIZE);
      print_memstat("PROGRESS");
    }
  }

  // If the kernel is correct, we should never reach this line.
  printf("swapfulltest: FAILED! Process was not killed by the kernel.\n");
  exit(1);
}