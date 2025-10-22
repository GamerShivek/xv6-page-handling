#include "types.h"
#include "param.h"
#include "memlayout.h"
#include "riscv.h"
#include "spinlock.h"
#include "proc.h"
#include "defs.h"
#include "elf.h"
#include "stat.h"
#include "file.h"

// static int loadseg(pde_t *, uint64, struct inode *, uint, uint);
// PART 3 START
// ############## LLM Generated Code Begins ##############
void
format_swap_filename(int pid, char *buf, int max)
{
  char pid_str[16];
  int i = 0, len = 0;

  // Simple integer to string conversion
  if (pid == 0) {
    pid_str[i++] = '0';
  } else {
    int temp_pid = pid;
    while(temp_pid > 0){
      pid_str[i++] = (temp_pid % 10) + '0';
      temp_pid /= 10;
    }
    // Reverse the string
    for(int j=0; j < i/2; j++){
      char temp = pid_str[j];
      pid_str[j] = pid_str[i-1-j];
      pid_str[i-1-j] = temp;
    }
  }
  pid_str[i] = '\0';
  
  safestrcpy(buf, "/pgswp", max);
  len = strlen(buf);
  safestrcpy(buf + len, pid_str, max - len);
}

// Create swap file for a process if it doesn't have one
// Returns 0 on success, -1 on failure
int
create_swap_file_for_proc(struct proc *p)
{
  if(p->swap_file != 0 && p->swap_file->ip != 0) {
    return 0; // Already has a swap file
  }
  
  char swap_filename[MAXPATH];
  struct inode *swap_inode;
  
  format_swap_filename(p->pid, swap_filename, MAXPATH);
  
  begin_op();
  swap_inode = create(swap_filename, T_FILE, 0, 0);
  if(swap_inode == 0){
    end_op();
    return -1;
  }
  
  if((p->swap_file = filealloc()) == 0) {
    iunlockput(swap_inode);
    end_op();
    return -1;
  }
  
  p->swap_file->type = FD_INODE;
  p->swap_file->ip = swap_inode;
  p->swap_file->readable = 1;
  p->swap_file->writable = 1;
  p->swap_file->off = 0;
  
  iunlock(swap_inode);
  end_op();
  
  return 0;
}
// ############## LLM Generated Code Ends ##############
// PART 3 END

// map ELF permissions to PTE permission bits.
int flags2perm(int flags)
{
    int perm = 0;
    if(flags & 0x1)
      perm = PTE_X;
    if(flags & 0x2)
      perm |= PTE_W;
    if(flags & 0x4)
        perm |= PTE_R;
    return perm;
}

//
// the implementation of the exec() system call
//
int
kexec(char *path, char **argv)
{
  char *s, *last;
  int i, off;
  uint64 argc, sz = 0, sp, ustack[MAXARG], stackbase;
  struct elfhdr elf;
  struct inode *ip;
  struct proghdr ph;
  pagetable_t pagetable = 0, oldpagetable;
  struct proc *p = myproc();

  begin_op();

  // Open the executable file.
  if((ip = namei(path)) == 0){
    end_op();
    return -1;
  }
  ilock(ip);

  p->exe = idup(ip);

  // Read the ELF header.
  if(readi(ip, 0, (uint64)&elf, 0, sizeof(elf)) != sizeof(elf))
    goto bad;

  // Is this really an ELF file?
  if(elf.magic != ELF_MAGIC)
    goto bad;

  if((pagetable = proc_pagetable(p)) == 0)
    goto bad;

  uint64 text_start = -1, text_end = 0, data_start = -1, data_end = 0;

  // Load program into memory.
  for(i=0, off=elf.phoff; i<elf.phnum; i++, off+=sizeof(ph)){
    if(readi(ip, 0, (uint64)&ph, off, sizeof(ph)) != sizeof(ph))
      goto bad;
    if(ph.type != ELF_PROG_LOAD)
      continue;
    if(ph.memsz < ph.filesz)
      goto bad;
    if(ph.vaddr + ph.memsz < ph.vaddr)
      goto bad;

      // ############## LLM Generated Code Begins ##############
    // Instead of allocating, just update the process size.
    // The page table has no mappings for these addresses yet.
    // A page fault will occur on first access.
    if(ph.vaddr + ph.memsz > sz)
      sz = ph.vaddr + ph.memsz;

    // Track segment boundaries for the INIT-LAZYMAP log.
    // We identify the text segment by its executable permission (PTE_X).
    if(flags2perm(ph.flags) & PTE_X) {
      if(text_start == -1) text_start = ph.vaddr;
      text_end = ph.vaddr + ph.memsz;
      p->text_sz = ph.vaddr + ph.memsz;
    } else {
      if(data_start == -1) data_start = ph.vaddr;
      data_end = ph.vaddr + ph.memsz;
      p->data_sz = ph.vaddr + ph.memsz;
    }
    // ############## LLM Generated Code Ends ##############
  }
  iunlockput(ip);
  end_op();
  ip = 0;

  // PART 3
  uint64 oldsz = p->sz;

  // ############## LLM Generated Code Begins ##############
  // Before committing to the new image, create the swap file.
  char swap_filename[MAXPATH];
  struct inode *swap_inode;

  begin_op();
  format_swap_filename(p->pid, swap_filename, MAXPATH);
  // Create the file with type T_FILE.
  swap_inode = create(swap_filename, T_FILE, 0, 0);
  if(swap_inode == 0){
    end_op();
    goto bad;
  }
  
  // Open the file and store it in the proc structure.
  if((p->swap_file = filealloc()) == 0) {
    iunlockput(swap_inode);
    end_op();
    goto bad;
  }
  p->swap_file->type = FD_INODE;
  p->swap_file->ip = swap_inode;
  p->swap_file->readable = 1;
  p->swap_file->writable = 1;
  p->swap_file->off = 0;
  
  iunlock(swap_inode); // create() returns a locked inode
  end_op();
  // *** END OF SWAP FILE CREATION LOGIC ***
  // END OF PART 3
  //  ############## LLM Generated Code Ends ##############
  // Allocate some pages at the next page boundary.
  // Make the first inaccessible as a stack guard.
  // Use the rest as the user stack.
  sz = PGROUNDUP(sz);
  uint64 sz1;
  if((sz1 = uvmalloc(pagetable, sz, sz + (USERSTACK+1)*PGSIZE, PTE_W)) == 0)
    goto bad;
  sz = sz1;
  uvmclear(pagetable, sz-(USERSTACK+1)*PGSIZE);
  sp = sz;
  stackbase = sp - USERSTACK*PGSIZE;

  // Copy argument strings into new stack, remember their
  // addresses in ustack[].
  for(argc = 0; argv[argc]; argc++) {
    if(argc >= MAXARG)
      goto bad;
    sp -= strlen(argv[argc]) + 1;
    sp -= sp % 16; // riscv sp must be 16-byte aligned
    if(sp < stackbase)
      goto bad;
    if(copyout(pagetable, sp, argv[argc], strlen(argv[argc]) + 1) < 0)
      goto bad;
    ustack[argc] = sp;
  }
  ustack[argc] = 0;

  // push a copy of ustack[], the array of argv[] pointers.
  sp -= (argc+1) * sizeof(uint64);
  sp -= sp % 16;
  if(sp < stackbase)
    goto bad;
  if(copyout(pagetable, sp, (char *)ustack, (argc+1)*sizeof(uint64)) < 0)
    goto bad;

  // a0 and a1 contain arguments to user main(argc, argv)
  // argc is returned via the system call return
  // value, which goes in a0.
  p->trapframe->a1 = sp;

  // Save program name for debugging.
  for(last=s=path; *s; s++)
    if(*s == '/')
      last = s+1;
  safestrcpy(p->name, last, sizeof(p->name));
    
  // Commit to the user image.
  oldpagetable = p->pagetable;
  p->pagetable = pagetable;
  p->sz = sz;
  p->trapframe->epc = elf.entry;  // initial program counter = ulib.c:start()
  p->trapframe->sp = sp; // initial stack pointer
  proc_freepagetable(oldpagetable, oldsz);

  // ############## LLM Generated Code Begins ##############
  // The stack top is the highest address after allocating the stack pages.
  uint64 stack_top = sz;
  // If no data segment was found, its range is empty at the end of the text segment.
  if(data_start == -1) {
    data_start = data_end = text_end;
    // Also ensure p->data_sz reflects this, so vmfault classifies heap correctly.
    p->data_sz = data_end;
  }
  // Update the earlier log with final stack top for clarity.
  printf("[pid %d] INIT-LAZYMAP text=[0x%lx,0x%lx) data=[0x%lx,0x%lx) heap_start=0x%lx stack_top=0x%lx\n",
    p->pid, text_start, text_end, data_start, data_end, PGROUNDUP(data_end), stack_top);

  if(ip){
    iunlockput(ip);
    // Keep p->exe for lazy page loading. It will be cleaned up on process exit.
    end_op();
  }
  return argc; // this ends up in a0, the first argument to main(argc, argv)
  // ############## LLM Generated Code Ends ##############       
 bad:
  if(pagetable)
    proc_freepagetable(pagetable, sz);
  if(ip){
    iunlockput(ip);
    end_op();
  }
  return -1;
}

