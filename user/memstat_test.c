#include "kernel/types.h"
#include "user/user.h"
#include "user/memstat.h"

int main()
{
  struct proc_mem_stat stat;
  char *mem;
  int i;
  
  printf("memstat_test: starting memstat system call test\n");
  
  // Get initial memory status
  if (memstat(&stat) < 0) {
    printf("memstat_test: memstat failed\n");
    exit(1);
  }
  
  printf("Initial state:\n");
  printf("  PID: %d\n", stat.pid);
  printf("  Total pages: %d\n", stat.num_pages_total);
  printf("  Resident pages: %d\n", stat.num_resident_pages);
  printf("  Swapped pages: %d\n", stat.num_swapped_pages);
  printf("  Next FIFO seq: %d\n", stat.next_fifo_seq);
  
  // Show first few pages
  printf("First few pages:\n");
  for (i = 0; i < stat.num_pages_total && i < 10; i++) {
    printf("  Page %d: va=0x%x state=%s dirty=%d seq=%d slot=%d\n", 
           i, stat.pages[i].va,
           stat.pages[i].state == UNMAPPED ? "UNMAPPED" :
           stat.pages[i].state == RESIDENT ? "RESIDENT" : "SWAPPED",
           stat.pages[i].is_dirty,
           stat.pages[i].seq,
           stat.pages[i].swap_slot);
  }
  
  // Allocate some memory
  printf("\nAllocating 20 pages...\n");
  mem = sbrk(20 * 4096);
  if (mem == (char*)-1) {
    printf("memstat_test: sbrk failed\n");
    exit(1);
  }
  
  // Write to some pages
  for (i = 0; i < 10; i++) {
    mem[i * 4096] = 'A' + i;
  }
  
  // Get memory status after allocation
  if (memstat(&stat) < 0) {
    printf("memstat_test: memstat failed\n");
    exit(1);
  }
  
  printf("\nAfter allocation and writes:\n");
  printf("  PID: %d\n", stat.pid);
  printf("  Total pages: %d\n", stat.num_pages_total);
  printf("  Resident pages: %d\n", stat.num_resident_pages);
  printf("  Swapped pages: %d\n", stat.num_swapped_pages);
  printf("  Next FIFO seq: %d\n", stat.next_fifo_seq);
  
  printf("memstat_test: completed successfully\n");
  exit(0);
}