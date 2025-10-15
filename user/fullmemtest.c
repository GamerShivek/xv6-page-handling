#include "kernel/types.h"
#include "user/user.h"

// Define constants to match kernel-side definitions
#define PGSIZE 4096
#define MAX_SWAP_PAGES 1024

// We will allocate enough memory to fill the swap file
#define MEM_SIZE (MAX_SWAP_PAGES * PGSIZE)

int main()
{
  printf("fullmemtest: starting comprehensive memory test.\n");

  printf("fullmemtest: Allocating %d bytes...\n", MEM_SIZE);
  char *mem = sbrk(MEM_SIZE);
  if (mem == (char*)-1) {
    printf("fullmemtest: sbrk failed.\n");
    exit(1);
  }
  printf("fullmemtest: sbrk successful.\n");

  // Phase 1: Write to all pages to make them dirty.
  // This will fill physical memory and force many pages to be swapped out.
  printf("fullmemtest: Phase 1: Writing to all pages...\n");
  for (int i = 0; i < MEM_SIZE; i += PGSIZE) {
    mem[i] = (char)(i / PGSIZE); // Store a unique value in each page
  }
  printf("fullmemtest: Phase 1: Finished writing. Many pages should be swapped out.\n");

  // Phase 2: Read all pages back and verify data integrity.
  // This will force swapped-out pages to be swapped back in.
  printf("fullmemtest: Phase 2: Reading and verifying all pages...\n");
  for (int i = 0; i < MEM_SIZE; i += PGSIZE) {
    char expected = (char)(i / PGSIZE);
    if (mem[i] != expected) {
      printf("fullmemtest: DATA INTEGRITY FAILED!\n");
      printf("At address %p: expected %d, got %d\n", &mem[i], expected, mem[i]);
      exit(1);
    }
  }
  printf("fullmemtest: Phase 2: Finished verifying. Data integrity OK.\n");

  printf("fullmemtest: ALL TESTS PASSED!\n");
  exit(0);
}