#include "kernel/types.h"
#include "user/user.h"
#include "user/memstat.h"

#define PGSIZE 4096
#define NUM_PAGES 50  // Allocate 50 pages (more than resident set of 16)

void print_memstat(const char* label) {
  struct proc_mem_stat stat;
  if (memstat(&stat) < 0) {
    printf("memstat failed\\n");
    return;
  }
  printf("\n=== MEMSTAT %s ===\n", label);
  printf("PID: %d, Total: %d, Resident: %d, Swapped: %d, Next seq: %d\n",
         stat.pid, stat.num_pages_total, stat.num_resident_pages, 
         stat.num_swapped_pages, stat.next_fifo_seq);
  
  // Show detailed page states for first 20 pages
  printf("Page details (first 20):\n");
  for (int i = 0; i < stat.num_pages_total && i < 20; i++) {
    const char* state_str = stat.pages[i].state == UNMAPPED ? "UNMAPPED" :
                           stat.pages[i].state == RESIDENT ? "RESIDENT" : "SWAPPED";
    printf("  Page %d: va=0x%lx %s dirty=%d seq=%d slot=%d\n", 
           i, (unsigned long)stat.pages[i].va, state_str,
           stat.pages[i].is_dirty, stat.pages[i].seq, stat.pages[i].swap_slot);
  }
}

int main()
{
  printf("swapintest: starting. This test should show SWAPIN operations.\n");
  print_memstat("INITIAL");

  char *mem = sbrk(NUM_PAGES * PGSIZE);
  if (mem == (char*)-1) {
    printf("swapintest: sbrk failed.\n");
    exit(1);
  }

  printf("swapintest: writing to all pages (first pass)...\n");
  // First pass: write to all pages, causes some to be swapped out
  for (int i = 0; i < NUM_PAGES; i++) {
    mem[i * PGSIZE] = 'A' + (i % 26);
    if (i % 10 == 0) {
      printf("swapintest: wrote to page %d\n", i);
    }
  }
  print_memstat("AFTER FIRST PASS");

  printf("swapintest: reading some pages (second pass - should cause SWAPIN)...\n");
  // Second pass: read only first 25 pages, leaving some in swap
  for (int i = 0; i < 25; i++) {
    char c = mem[i * PGSIZE];  // This should trigger SWAPIN for evicted pages
    if (c != 'A' + (i % 26)) {
      printf("swapintest: ERROR! Page %d has wrong value: expected %c, got %c\n", 
             i, 'A' + (i % 26), c);
      exit(1);
    }
    if (i % 10 == 0) {
      printf("swapintest: read page %d successfully\n", i);
      print_memstat("MID-READ");
    }
  }

  printf("swapintest: SUCCESS! First 25 pages read correctly.\n");
  printf("Note: Pages 25-49 may still be in swap since we didn't access them.\n");
  print_memstat("FINAL");
  exit(0);
}