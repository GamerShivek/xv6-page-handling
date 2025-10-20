#include "types.h"
#include "param.h"
#include "memlayout.h"
#include "riscv.h"
#include "spinlock.h"
#include "proc.h"
#include "defs.h"

struct spinlock tickslock;
uint ticks;

extern char trampoline[], uservec[];

// in kernelvec.S, calls kerneltrap().
void kernelvec();

extern int devintr();

void
trapinit(void)
{
  initlock(&tickslock, "time");
}

// set up to take exceptions and traps while in the kernel.
void
trapinithart(void)
{
  w_stvec((uint64)kernelvec);
}

//
// handle an interrupt, exception, or system call from user space.
// called from, and returns to, trampoline.S
// return value is user satp for trampoline.S to switch to.
//
uint64
usertrap(void)
{
  int which_dev = 0;

  if((r_sstatus() & SSTATUS_SPP) != 0)
    panic("usertrap: not from user mode");

  // send interrupts and exceptions to kerneltrap(),
  // since we're now in the kernel.
  w_stvec((uint64)kernelvec);  //DOC: kernelvec

  struct proc *p = myproc();
  
  // save user program counter.
  p->trapframe->epc = r_sepc();
  
  if(r_scause() == 8){
    // system call

    if(killed(p))
      kexit(-1);

    // sepc points to the ecall instruction,
    // but we want to return to the next instruction.
    p->trapframe->epc += 4;

    // an interrupt will change sepc, scause, and sstatus,
    // so enable only now that we're done with those registers.
    intr_on();

    syscall();
  } else if((which_dev = devintr()) != 0){
    // ok
    // ############## LLM Generated Code Begins ##############
  } else if(r_scause() == 12 || r_scause() == 13 || r_scause() == 15) {
    // Page fault
    // *** PART 2 modification: always call vmfault, which will handle all cases.
    uint64 va = r_stval();
    pte_t *pte;

    acquire(&p->lock);
    if (PGROUNDDOWN(va) >= MAXVA) {
      // Out-of-range faulting address; don't walk.
      pte = 0;
    } else {
      pte = walk(p->pagetable, va, 0);
    }

   // Case 1: Software Dirty Bit (Write-Protection Fault)
   // The page is present but not writable, and the process is trying to write.
   if(r_scause() == 15 && pte != 0 && (*pte & PTE_V) && !(*pte & PTE_W)) {
      // Only upgrade to writable if it's NOT an executable page and NOT in text region
      // Executable pages (PTE_X) and text region should never be writable
      if((*pte & PTE_X) || PGROUNDDOWN(va) < p->data_sz) {
        // This is an invalid write to text/executable region
        release(&p->lock);
        // Fall through to else block to call vmfault which will kill the process
        if(vmfault(p->pagetable, va, r_scause()) == 0) {
          setkilled(p);
        }
      } else {
        // This is a "soft" fault. We handle it by making the page writable.
        // Log the event.
        printf("[pid %d] PAGEFAULT va=0x%lx access=write cause=write-protect\n", p->pid, va);

        *pte |= PTE_W; // Upgrade permissions to writable.
        // Ensure hardware sees the updated PTE permissions.
        sfence_vma();

        // Find this page in the resident list and set its software dirty bit.
        // If not in resident list, add it first (pages from exec uvmalloc).
        int found = 0;
        for(int i = 0; i < p->resident_page_count; i++) {
          int idx = (p->fifo_head + i) % MAX_RESIDENT_PAGES;
          if(p->resident_pages[idx] == PGROUNDDOWN(va)) {
            p->is_dirty[idx] = 1;
            found = 1;
            break;
          }
        }
        
        // If page not in resident set, add it now (must be from eager allocation)
        if(!found) {
          if(p->resident_page_count >= MAX_RESIDENT_PAGES) {
            // Resident set is full, need to evict. Release lock to call evict_page.
            release(&p->lock);
            evict_page();
            acquire(&p->lock);
          }
          // Add to resident set and mark dirty
          p->resident_pages[p->fifo_tail] = PGROUNDDOWN(va);
          p->is_dirty[p->fifo_tail] = 1;
          p->fifo_tail = (p->fifo_tail + 1) % MAX_RESIDENT_PAGES;
          p->resident_page_count++;
          printf("[pid %d] RESIDENT va=0x%lx seq=%d\n", p->pid, PGROUNDDOWN(va), p->fifo_seq++);
        }
        
        release(&p->lock);
      }
    } else {
      // Case 2: Not-Present Fault (Demand Paging) or Invalid Access
      // The page is not in memory at all, or the access is otherwise invalid.
      release(&p->lock); // Release lock before calling vmfault, which can sleep.
      
      // We call vmfault to handle the fault. vmfault is responsible for
      // all logging (including the initial PAGEFAULT log) and returns 0 on failure.
      if(vmfault(p->pagetable, va, r_scause()) == 0) {
        setkilled(p);
      }
    }
  } else if(r_scause() == 2) {
    // Illegal instruction. This can happen if an exec page was incorrectly
    // treated as data/heap and mapped with zeroed memory. Try to treat it
    // as an instruction page fault for the current PC and demand-load it.
    uint64 pc = r_sepc();
    // Try to fault-in as exec; vmfault returns 0 on failure.
    if(vmfault(p->pagetable, pc, 12) == 0) {
      printf("usertrap(): unexpected scause 0x%lx pid=%d\n", r_scause(), p->pid);
      printf("            sepc=0x%lx stval=0x%lx\n", r_sepc(), r_stval());
      setkilled(p);
    }
    // ############## LLM Generated Code Ends ##############
  } else {
    printf("usertrap(): unexpected scause 0x%lx pid=%d\n", r_scause(), p->pid);
    printf("            sepc=0x%lx stval=0x%lx\n", r_sepc(), r_stval());
    setkilled(p);
  }

  if(killed(p))
    kexit(-1);

  // give up the CPU if this is a timer interrupt.
  if(which_dev == 2)
    yield();

  prepare_return();

  // the user page table to switch to, for trampoline.S
  uint64 satp = MAKE_SATP(p->pagetable);

  // return to trampoline.S; satp value in a0.
  return satp;
}

//
// set up trapframe and control registers for a return to user space
//
void
prepare_return(void)
{
  struct proc *p = myproc();

  // we're about to switch the destination of traps from
  // kerneltrap() to usertrap(). because a trap from kernel
  // code to usertrap would be a disaster, turn off interrupts.
  intr_off();

  // send syscalls, interrupts, and exceptions to uservec in trampoline.S
  uint64 trampoline_uservec = TRAMPOLINE + (uservec - trampoline);
  w_stvec(trampoline_uservec);

  // set up trapframe values that uservec will need when
  // the process next traps into the kernel.
  p->trapframe->kernel_satp = r_satp();         // kernel page table
  p->trapframe->kernel_sp = p->kstack + PGSIZE; // process's kernel stack
  p->trapframe->kernel_trap = (uint64)usertrap;
  p->trapframe->kernel_hartid = r_tp();         // hartid for cpuid()

  // set up the registers that trampoline.S's sret will use
  // to get to user space.
  
  // set S Previous Privilege mode to User.
  unsigned long x = r_sstatus();
  x &= ~SSTATUS_SPP; // clear SPP to 0 for user mode
  x |= SSTATUS_SPIE; // enable interrupts in user mode
  w_sstatus(x);

  // set S Exception Program Counter to the saved user pc.
  w_sepc(p->trapframe->epc);
}

// interrupts and exceptions from kernel code go here via kernelvec,
// on whatever the current kernel stack is.
void 
kerneltrap()
{
  int which_dev = 0;
  uint64 sepc = r_sepc();
  uint64 sstatus = r_sstatus();
  uint64 scause = r_scause();
  
  if((sstatus & SSTATUS_SPP) == 0)
    panic("kerneltrap: not from supervisor mode");
  if(intr_get() != 0)
    panic("kerneltrap: interrupts enabled");

  if((which_dev = devintr()) == 0){
    // interrupt or trap from an unknown source
    printf("scause=0x%lx sepc=0x%lx stval=0x%lx\n", scause, r_sepc(), r_stval());
    panic("kerneltrap");
  }

  // give up the CPU if this is a timer interrupt.
  if(which_dev == 2 && myproc() != 0)
    yield();

  // the yield() may have caused some traps to occur,
  // so restore trap registers for use by kernelvec.S's sepc instruction.
  w_sepc(sepc);
  w_sstatus(sstatus);
}

void
clockintr()
{
  if(cpuid() == 0){
    acquire(&tickslock);
    ticks++;
    wakeup(&ticks);
    release(&tickslock);
  }

  // ask for the next timer interrupt. this also clears
  // the interrupt request. 1000000 is about a tenth
  // of a second.
  w_stimecmp(r_time() + 1000000);
}

// check if it's an external interrupt or software interrupt,
// and handle it.
// returns 2 if timer interrupt,
// 1 if other device,
// 0 if not recognized.
int
devintr()
{
  uint64 scause = r_scause();

  if(scause == 0x8000000000000009L){
    // this is a supervisor external interrupt, via PLIC.

    // irq indicates which device interrupted.
    int irq = plic_claim();

    if(irq == UART0_IRQ){
      uartintr();
    } else if(irq == VIRTIO0_IRQ){
      virtio_disk_intr();
    } else if(irq){
      printf("unexpected interrupt irq=%d\n", irq);
    }

    // the PLIC allows each device to raise at most one
    // interrupt at a time; tell the PLIC the device is
    // now allowed to interrupt again.
    if(irq)
      plic_complete(irq);

    return 1;
  } else if(scause == 0x8000000000000005L){
    // timer interrupt.
    clockintr();
    return 2;
  } else {
    return 0;
  }
}

