# xv6 — Virtual Memory Management

> **A modified xv6-riscv kernel implementing Demand Paging, FIFO Page Replacement, Per-Process Swapping, and a `memstat()` system call**

---

## Table of Contents

1. [Overview](#overview)
2. [Core Architecture](#core-architecture)
3. [Features](#features)
   - [Demand Paging / Lazy Allocation](#1-demand-paging--lazy-allocation)
   - [FIFO Page Replacement](#2-fifo-page-replacement)
   - [Per-Process Swapping](#3-per-process-swapping)
   - [memstat() System Call](#4-memstat-system-call)
   - [Bonus: Clean-Preference Eviction (CPE)](#bonus-clean-preference-eviction-cpe)
4. [Kernel Constants](#kernel-constants)
5. [Data Structures](#data-structures)
6. [Page Fault Handling Flow](#page-fault-handling-flow)
7. [Logging Format](#logging-format)
8. [Test Programs](#test-programs)
9. [Building and Running](#building-and-running)
10. [File Map](#file-map)

---

## Overview

This repository contains a heavily modified **xv6-riscv** kernel designed under the operating philosophy of **strict resource conservation**. Physical memory is never allocated speculatively — every frame is granted only when a process actually touches a virtual address.

When physical memory is exhausted, the kernel seamlessly **evicts** the oldest resident page of the faulting process to a dedicated **per-process swap file**, then satisfies the fault from the newly freed frame.

```
Process Access → Page Fault → Kernel Handler → (alloc frame OR evict+alloc) → Map & Resume
```

---

## Core Architecture

```
┌─────────────────────────────────────────────────────────┐
│                   User Process                          │
│  Virtual Address Space (text | data | heap | stack)     │
│  Pages are UNMAPPED until first access                  │
└────────────────────┬────────────────────────────────────┘
                     │  Page Fault (scause 12/13/15)
                     ▼
┌─────────────────────────────────────────────────────────┐
│                  trap.c  →  usertrap()                  │
│  • Write-protect fault  → mark dirty, upgrade PTE_W     │
│  • Not-present fault    → dispatch to vmfault()         │
└────────────────────┬────────────────────────────────────┘
                     ▼
┌─────────────────────────────────────────────────────────┐
│                    vm.c  →  vmfault()                   │
│  1. Validate address (text / data / heap / stack)       │
│  2. Check swap map → restore from swap file if needed   │
│  3. kalloc() → if NULL, run evict_page()                │
│  4. Load page (ELF / zero-fill / swap)                  │
│  5. Map into pagetable, add to resident set             │
└─────────────────────────────────────────────────────────┘
                     ▼
┌─────────────────────────────────────────────────────────┐
│               Per-Process Swap File                     │
│  /pgswp<PID>  (max 1024 pages = 4 MB)                   │
│  Bitmap (swap_map[]) tracks free/used slots             │
└─────────────────────────────────────────────────────────┘
```

---

## Features

### 1. Demand Paging / Lazy Allocation

The traditional eager-allocation model has been entirely replaced.

| Event | Old xv6 Behaviour | New Behaviour |
|---|---|---|
| `exec()` | Loads all segments into physical memory | Only maps virtual address space; no physical frames allocated |
| `sbrk(n)` | Allocates physical pages immediately | Increments `proc->sz` only |
| First access | No fault | Page fault → kernel allocates frame on demand |

**Fault resolution logic (`vmfault` in `vm.c`):**

| Region | Page Source |
|---|---|
| Text segment (`va < text_sz`) | Read from ELF executable via `proc->exe` |
| Data/BSS segment (`text_sz ≤ va < data_sz`) | Read from ELF executable (BSS → zero fill) |
| Heap (`data_sz ≤ va < sz`) | Zero-filled physical page |
| Stack guard (one page below `sp`) | Zero-filled physical page |
| Any other address | **Process killed** |

**Cause codes handled in `trap.c`:**

| `scause` | Meaning |
|---|---|
| `12` | Instruction page fault |
| `13` | Load page fault |
| `15` | Store/AMO page fault |
| `2` | Illegal instruction (re-routed to demand-load PC page) |

---

### 2. FIFO Page Replacement

When `kalloc()` returns `NULL` (no free frames), the kernel evicts the **oldest resident page** of the current process before retrying the allocation.

**Resident set tracking (per `struct proc`):**

```c
uint64 resident_pages[MAX_RESIDENT_PAGES]; // circular buffer of VAs
char   is_dirty[MAX_RESIDENT_PAGES];       // software dirty bits
int    resident_page_count;                // current occupancy
int    fifo_head;                          // oldest page index
int    fifo_tail;                          // next insertion index
uint   fifo_seq;                           // monotonic sequence counter
```

- `MAX_RESIDENT_PAGES = 16` (configurable in `param.h`)
- The process is **isolated** — it can only evict its own pages
- Eviction is triggered exclusively when the system-wide free list is empty

---

### 3. Per-Process Swapping

Evicted pages are persisted in isolated swap files.

#### Swap File Lifecycle

| Event | Action |
|---|---|
| `fork()` / `exec()` | Swap file `/pgswp<PID>` created and opened |
| Page eviction (dirty) | Page written to a free slot in the swap file |
| Page eviction (clean) | Page simply discarded; reload from ELF on next access |
| Page fault on swapped VA | Page read from swap file, slot freed, page remapped |
| Process exit / `wait()` | Swap file deleted from filesystem |

#### Swap Slot Management

```c
char swap_map[MAX_SWAP_PAGES / 8]; // bitmap; 1 bit per slot
// MAX_SWAP_PAGES = 1024  (4 MB limit per process)
```

A bit-packed bitmap tracks free/used slots. Slot indices are stored in the PTE's upper bits when a page is evicted.

#### Capacity Guard

If a **dirty** page must be evicted but the swap file is full (1024 slots used), the process is **terminated** immediately to protect system stability.

---

### 4. `memstat()` System Call

A new system call, `memstat()`, provides detailed virtual memory introspection for auditing and testing.

**Syscall signature:**

```c
int memstat(struct proc_mem_stat *stat);
```

**`struct proc_mem_stat` (defined in `kernel/memstat.h` and `user/memstat.h`):**

```c
struct proc_mem_stat {
  int pid;
  int num_pages_total;      // Total virtual pages in address space
  int num_resident_pages;   // Pages currently in physical memory
  int num_swapped_pages;    // Pages currently in swap file
  int next_fifo_seq;        // Next sequence number to be assigned
  struct page_stat pages[MAX_PAGES_INFO]; // Per-page detail (up to 128)
};
```

**`struct page_stat`:**

```c
struct page_stat {
  uint va;        // Page-aligned virtual address
  int  state;     // UNMAPPED (0), RESIDENT (1), or SWAPPED (2)
  int  is_dirty;  // 1 if page has been written to since load
  int  seq;       // FIFO sequence number when page became resident
  int  swap_slot; // Swap slot index (valid only when SWAPPED)
};
```

**Page state constants:**

| Constant | Value | Meaning |
|---|---|---|
| `UNMAPPED` | `0` | Virtual page exists but no physical frame assigned |
| `RESIDENT` | `1` | Mapped to a physical frame in memory |
| `SWAPPED` | `2` | Evicted; data lives in swap file slot |

---

### Bonus: Clean-Preference Eviction (CPE)

In addition to standard FIFO, the kernel implements an alternative **Clean-Preference Eviction** algorithm.

#### Rationale

Disk I/O is expensive. Evicting a clean page is free — it can be reloaded from the executable without a swap write. CPE minimises disk I/O by preferring clean victims.

#### Algorithm

```
Scan resident set (FIFO order):
  ├─ Track the absolute oldest page (fallback)
  └─ Find the oldest CLEAN page
      ├─ Found clean page  → evict it (no swap write needed)
      └─ No clean page     → evict the oldest dirty page (fallback)
```

This reduces swap file fragmentation and I/O pressure while maintaining the same logging contract as standard FIFO.

---

## Kernel Constants

Defined in `kernel/param.h`:

| Constant | Value | Description |
|---|---|---|
| `MAX_RESIDENT_PAGES` | `16` | Maximum pages per process in physical memory |
| `MAX_SWAP_PAGES` | `1024` | Maximum swap slots per process (= 4 MB) |
| `MAX_PAGES_INFO` | `128` | Maximum pages reported per `memstat()` call |
| `NPROC` | `64` | Maximum concurrent processes |
| `USERSTACK` | `1` | User stack pages |

---

## Data Structures

### `struct proc` (relevant fields, `kernel/proc.h`)

```c
// Demand paging / executable backing
struct inode *exe;              // Open handle to ELF binary
uint64        text_sz;          // End of text segment
uint64        data_sz;          // End of data segment

// FIFO resident set (circular buffer)
uint64 resident_pages[MAX_RESIDENT_PAGES];
char   is_dirty[MAX_RESIDENT_PAGES];
int    resident_page_count;
int    fifo_head;
int    fifo_tail;
uint   fifo_seq;                // Monotonic sequence counter

// Swap
struct file *swap_file;
char swap_map[MAX_SWAP_PAGES / 8];  // Bit-packed free/used bitmap
```

---

## Page Fault Handling Flow

```
usertrap() [trap.c]
│
├── scause == 8  → syscall path
│
├── scause == 12/13/15  → Page fault
│   │
│   ├── scause == 15 AND pte valid AND NOT writable
│   │   ├── Page is text/exec → kill process
│   │   └── Soft write-protect fault
│   │       ├── Log: PAGEFAULT va=... access=write cause=write-protect
│   │       ├── Set PTE_W, sfence_vma()
│   │       └── Mark is_dirty in resident set
│   │
│   └── Not-present OR invalid
│       └── vmfault(pagetable, va, cause) [vm.c]
│           ├── Validate VA (kill if invalid)
│           ├── Check swap_map → SWAPIN if found
│           ├── Log: PAGEFAULT va=... access=...
│           ├── kalloc()
│           │   └── NULL → MEMFULL
│           │           → evict_page() [VICTIM + EVICT + SWAPOUT]
│           │           → retry kalloc()
│           ├── Load content (ELF read / zero-fill / swap read)
│           ├── mappages() → install PTE
│           ├── Add to resident_pages[], assign fifo_seq
│           └── Log: ALLOC va=... → RESIDENT va=... seq=...
│
└── scause == 2  → Illegal instruction
    └── vmfault(pagetable, pc, 12)  [treat as instruction fault]
```

---

## Logging Format

All VM events emit strictly formatted console messages. Addresses are always **page-aligned, lowercase hex** with `0x` prefix.

| Event | Log Pattern |
|---|---|
| Page fault | `[pid N] PAGEFAULT va=0x<addr> access=<read\|write\|exec> cause=<...>` |
| Memory full | `[pid N] MEMFULL` |
| Victim selected | `[pid N] VICTIM va=0x<addr> seq=<N> dirty=<0\|1>` |
| Page evicted | `[pid N] EVICT va=0x<addr>` |
| Swap write | `[pid N] SWAPOUT va=0x<addr> slot=<N>` |
| Frame allocated | `[pid N] ALLOC va=0x<addr>` |
| Page made resident | `[pid N] RESIDENT va=0x<addr> seq=<N>` |
| Swap read | `[pid N] SWAPIN va=0x<addr> slot=<N>` |
| Write-protect fault | `[pid N] PAGEFAULT va=0x<addr> access=write cause=write-protect` |

**Canonical event ordering for a full demand-paging eviction cycle:**

```
PAGEFAULT → MEMFULL → VICTIM → EVICT → SWAPOUT → ALLOC → RESIDENT
```

---

## Test Programs

Located in `user/`:

| Program | Purpose |
|---|---|
| `memstat_test` | Exercises `memstat()` syscall; allocates 20 pages via `sbrk`, writes to 10, prints before/after stats |
| `swapintest` | Allocates pages beyond `MAX_RESIDENT_PAGES` to trigger eviction and then re-accesses to trigger swap-in |
| `swapfulltest` | Fills the swap file to capacity to test the 1024-slot limit and process termination guard |
| `fullmemtest` | Exhausts all physical memory to verify MEMFULL → eviction path |
| `part2_test` | General page replacement regression test |
| `logstress` | Stress-tests the logging path under concurrent memory pressure |
| `forphan` / `dorphan` | Fork/orphan tests for swap-file lifecycle on `wait()` |

---

## Building and Running

**Prerequisites:**
- RISC-V GNU toolchain (`riscv64-unknown-elf-*`)
- QEMU with `riscv64-softmmu` support

**Commands:**

```bash
# Clean previous build artifacts
make clean

# Build and boot the kernel in QEMU
make qemu
```

**Run a test program from the xv6 shell:**

```
$ memstat_test
$ swapintest
$ swapfulltest
$ fullmemtest
```

---

## File Map

| File | Role |
|---|---|
| `kernel/trap.c` | Page fault entry point (`usertrap`); dispatches to `vmfault` |
| `kernel/vm.c` | Core VM logic: `vmfault`, `evict_page`, swap I/O, page mapping |
| `kernel/proc.c` | Process lifecycle; swap file create/delete; resident set init |
| `kernel/proc.h` | `struct proc` with resident set, dirty bits, swap map fields |
| `kernel/memstat.h` | `struct proc_mem_stat` and `struct page_stat` definitions |
| `kernel/param.h` | `MAX_RESIDENT_PAGES`, `MAX_SWAP_PAGES` and other constants |
| `kernel/exec.c` | Modified `exec()` for lazy ELF loading (no eager page allocation) |
| `kernel/sysproc.c` | `sys_memstat()` implementation |
| `kernel/syscall.h` | System call number for `memstat` |
| `user/memstat.h` | User-space copy of `proc_mem_stat` / `page_stat` structs |
| `user/memstat_test.c` | `memstat()` usage demonstration |
| `user/swapintest.c` | Eviction + swap-in regression test |
| `user/swapfulltest.c` | Swap capacity limit test |

---

## Original xv6 Acknowledgements

xv6 is a re-implementation of Dennis Ritchie's and Ken Thompson's Unix Version 6, implemented for a modern RISC-V multiprocessor using ANSI C. Developed at MIT CSAIL. See <https://pdos.csail.mit.edu/6.1810/> for the original project and course materials.
