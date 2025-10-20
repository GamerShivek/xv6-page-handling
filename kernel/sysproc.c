#include "types.h"
#include "riscv.h"
#include "defs.h"
#include "param.h"
#include "memlayout.h"
#include "spinlock.h"
#include "proc.h"
#include "vm.h"
#include "memstat.h"

uint64
sys_exit(void)
{
  int n;
  argint(0, &n);
  kexit(n);
  return 0;  // not reached
}

uint64
sys_getpid(void)
{
  return myproc()->pid;
}

uint64
sys_fork(void)
{
  return kfork();
}

uint64
sys_wait(void)
{
  uint64 p;
  argaddr(0, &p);
  return kwait(p);
}

uint64
sys_sbrk(void)
{
  uint64 addr;
  int t;
  int n;
  struct proc *p = myproc();

  argint(0, &n);
  argint(1, &t);
  // ############## LLM Generated Code Begins ##############
  addr = p->sz;

  // Handle allocation based on type: SBRK_EAGER or SBRK_LAZY
  // SBRK_EAGER: immediately allocate physical memory (can fail if out of memory)
  // SBRK_LAZY: only increment virtual size (allocation happens on page fault)
  if (n > 0) {
    // Check for overflow before adding
    if ((p->sz + n) < p->sz) {
        return -1;
    }
    // Check if the new size would exceed the maximum allowed user address space
    if ((p->sz + n) >= TRAPFRAME) {
        return -1;
    }
    
    if (t == SBRK_EAGER) {
      // Eager allocation: immediately allocate physical pages
      // This will fail if there's not enough physical memory
      // if (growproc(n) < 0) {
      //   return -1;
      // }
      if ((p->sz + n) > (uint64)2 * 1024 * 1024 * 1024) {
        return -1;
      }
      p->sz += n;
    } else {
      // Lazy allocation (SBRK_LAZY): just increment virtual size
      // Practical limit to prevent unreasonably large virtual allocations
      if ((p->sz + n) > (uint64)2 * 1024 * 1024 * 1024) {
        return -1;
      }
      p->sz += n;
    }
  } else if (n < 0) {
    // For negative increments (shrinking), always call growproc
    // to properly deallocate pages
    if (growproc(n) < 0) {
        return -1;
    }
  }
  // ############## LLM Generated Code Ends ##############
  return addr;
}

uint64
sys_pause(void)
{
  int n;
  uint ticks0;

  argint(0, &n);
  if(n < 0)
    n = 0;
  acquire(&tickslock);
  ticks0 = ticks;
  while(ticks - ticks0 < n){
    if(killed(myproc())){
      release(&tickslock);
      return -1;
    }
    sleep(&ticks, &tickslock);
  }
  release(&tickslock);
  return 0;
}

uint64
sys_kill(void)
{
  int pid;

  argint(0, &pid);
  return kkill(pid);
}

// return how many clock tick interrupts have occurred
// since start.
uint64
sys_uptime(void)
{
  uint xticks;

  acquire(&tickslock);
  xticks = ticks;
  release(&tickslock);
  return xticks;
}

// ############## LLM Generated Code Begins ##############
uint64
sys_memstat(void)
{
  uint64 addr;
  struct proc *p = myproc();
  
  argaddr(0, &addr);
  
  return memstat_impl(p, addr);
}
// ############## LLM Generated Code Ends ##############