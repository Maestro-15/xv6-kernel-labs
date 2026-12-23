# mmap and munmap Implementation Changes

This document lists all the changes made to implement the `mmap` and `munmap` system calls for xv6.

---

## 1. kernel/syscall.h

Added system call numbers for mmap and munmap:

```c
#define SYS_mmap   22
#define SYS_munmap 23
```

---

## 2. kernel/syscall.c

Added extern prototypes:

```c
extern uint64 sys_mmap(void);
extern uint64 sys_munmap(void);
```

Added to syscalls array:

```c
[SYS_mmap]    sys_mmap,
[SYS_munmap]  sys_munmap,
```

---

## 3. user/user.h

Added function declarations (inside `#ifdef LAB_MMAP` block at end of system calls section):

```c
#ifdef LAB_MMAP
void* mmap(void*, size_t, int, int, int, off_t);
int munmap(void*, size_t);
#endif
```

---

## 4. user/usys.pl

Added syscall stubs:

```perl
entry("mmap");
entry("munmap");
```

---

## 5. kernel/proc.h

Added VMA structure definition (after struct context):

```c
// Virtual Memory Area for mmap
#define NVMA 16
struct vma {
  int used;           // is this VMA in use?
  uint64 addr;        // starting virtual address
  uint64 length;      // length of the mapping
  int prot;           // protection flags (PROT_READ, PROT_WRITE)
  int flags;          // MAP_SHARED or MAP_PRIVATE
  struct file *f;     // the file being mapped
  uint64 offset;      // offset in the file
};
```

Added VMA array to struct proc:

```c
struct vma vmas[NVMA];       // Virtual memory areas for mmap
```

---

## 6. kernel/sysfile.c

Added include:

```c
#include "memlayout.h"
```

Added sys_mmap function:

```c
// mmap system call
uint64
sys_mmap(void)
{
  uint64 addr, length, offset;
  int prot, flags, fd;
  struct file *f;
  struct proc *p = myproc();
  struct vma *v = 0;
  uint64 va;
  int i;

  // Get arguments
  argaddr(0, &addr);     // addr (we assume it's always 0)
  argaddr(1, &length);   // length
  argint(2, &prot);      // prot
  argint(3, &flags);     // flags
  argint(4, &fd);        // fd
  argaddr(5, &offset);   // offset (we assume it's always 0)

  // Validate fd and get file
  if(fd < 0 || fd >= NOFILE || (f = p->ofile[fd]) == 0)
    return -1;

  // Check if the file is an inode (regular file)
  if(f->type != FD_INODE)
    return -1;

  // Check permission compatibility
  // If MAP_SHARED and PROT_WRITE, file must be writable
  if((flags & MAP_SHARED) && (prot & PROT_WRITE) && !f->writable)
    return -1;

  // Round up length to page boundary
  length = PGROUNDUP(length);
  if(length == 0)
    return -1;

  // Find a free VMA slot
  for(i = 0; i < NVMA; i++){
    if(p->vmas[i].used == 0){
      v = &p->vmas[i];
      break;
    }
  }
  if(v == 0)
    return -1;

  // Find an unused virtual address region
  // Place mmap regions starting from high addresses, just below TRAPFRAME
  // Each new region goes below the previous one
  va = TRAPFRAME;
  for(i = 0; i < NVMA; i++){
    if(p->vmas[i].used){
      if(p->vmas[i].addr < va)
        va = p->vmas[i].addr;
    }
  }
  va = va - length;

  // Initialize the VMA
  v->used = 1;
  v->addr = va;
  v->length = length;
  v->prot = prot;
  v->flags = flags;
  v->f = filedup(f);  // Increment reference count
  v->offset = offset;

  return va;
}
```

Added vma_writeback helper function:

```c
// Helper function to write back dirty pages for a VMA
static void
vma_writeback(struct vma *v, uint64 addr, uint64 len)
{
  struct proc *p = myproc();
  uint64 a, pa;
  pte_t *pte;
  int max, n;

  if(!(v->flags & MAP_SHARED))
    return;

  // Only write back if file is writable
  if(!v->f->writable)
    return;

  for(a = addr; a < addr + len; a += PGSIZE){
    pte = walk(p->pagetable, a, 0);
    if(pte == 0 || (*pte & PTE_V) == 0)
      continue;

    pa = PTE2PA(*pte);

    // Calculate file offset for this page
    uint64 file_offset = v->offset + (a - v->addr);

    // Calculate how many bytes to write (may be less than PGSIZE at end of file)
    ilock(v->f->ip);
    n = PGSIZE;
    if(file_offset + n > v->f->ip->size)
      n = v->f->ip->size - file_offset;
    if(n > 0){
      // Write a few blocks at a time to avoid exceeding the maximum log transaction size
      max = ((MAXOPBLOCKS-1-1-2) / 2) * BSIZE;
      int i = 0;
      while(i < n){
        int n1 = n - i;
        if(n1 > max)
          n1 = max;
        begin_op();
        if(writei(v->f->ip, 0, pa + i, file_offset + i, n1) != n1){
          end_op();
          break;
        }
        end_op();
        i += n1;
      }
    }
    iunlock(v->f->ip);
  }
}
```

Added sys_munmap function:

```c
// munmap system call
uint64
sys_munmap(void)
{
  uint64 addr, length;
  struct proc *p = myproc();
  struct vma *v = 0;
  int i;
  uint64 a;
  pte_t *pte;

  argaddr(0, &addr);
  argaddr(1, &length);

  // Round length up to page boundary
  length = PGROUNDUP(length);

  // Find the VMA containing this address
  for(i = 0; i < NVMA; i++){
    if(p->vmas[i].used && addr >= p->vmas[i].addr && 
       addr < p->vmas[i].addr + p->vmas[i].length){
      v = &p->vmas[i];
      break;
    }
  }

  if(v == 0)
    return -1;

  // Write back dirty pages if MAP_SHARED
  vma_writeback(v, addr, length);

  // Unmap the pages
  for(a = addr; a < addr + length; a += PGSIZE){
    pte = walk(p->pagetable, a, 0);
    if(pte && (*pte & PTE_V)){
      uint64 pa = PTE2PA(*pte);
      kfree((void*)pa);
      *pte = 0;
    }
  }

  // Update the VMA
  if(addr == v->addr && length == v->length){
    // Unmapping the entire region
    v->used = 0;
    fileclose(v->f);
    v->f = 0;
  } else if(addr == v->addr){
    // Unmapping from the start
    v->addr += length;
    v->offset += length;
    v->length -= length;
  } else if(addr + length == v->addr + v->length){
    // Unmapping from the end
    v->length -= length;
  } else {
    // Should not happen according to lab spec (no holes)
    return -1;
  }

  return 0;
}
```

---

## 7. kernel/trap.c

Added includes:

```c
#include "fcntl.h"
#include "sleeplock.h"
#include "fs.h"
#include "file.h"
```

Added mmap_fault function:

```c
// Handle a page fault for mmap'd regions
// Returns 0 on success, -1 on failure
static int
mmap_fault(uint64 va)
{
  struct proc *p = myproc();
  struct vma *v = 0;
  int i;
  char *mem;
  uint64 a;
  int perm;

  // Find the VMA containing this address
  for(i = 0; i < NVMA; i++){
    if(p->vmas[i].used && va >= p->vmas[i].addr &&
       va < p->vmas[i].addr + p->vmas[i].length){
      v = &p->vmas[i];
      break;
    }
  }

  if(v == 0)
    return -1;

  // Allocate a page of physical memory
  mem = kalloc();
  if(mem == 0)
    return -1;
  memset(mem, 0, PGSIZE);

  // Calculate file offset for this page
  a = PGROUNDDOWN(va);
  uint64 file_offset = v->offset + (a - v->addr);

  // Read file contents into the page
  ilock(v->f->ip);
  int n = PGSIZE;
  // Don't read past the end of the file
  if(file_offset < v->f->ip->size){
    if(file_offset + n > v->f->ip->size)
      n = v->f->ip->size - file_offset;
    readi(v->f->ip, 0, (uint64)mem, file_offset, n);
  }
  iunlock(v->f->ip);

  // Set page permissions
  perm = PTE_U;
  if(v->prot & PROT_READ)
    perm |= PTE_R;
  if(v->prot & PROT_WRITE)
    perm |= PTE_W;
  if(v->prot & PROT_EXEC)
    perm |= PTE_X;

  // Map the page into the process's address space
  if(mappages(p->pagetable, a, PGSIZE, (uint64)mem, perm) != 0){
    kfree(mem);
    return -1;
  }

  return 0;
}
```

Modified usertrap() to handle page faults - added this block after the device interrupt check:

```c
  } else if(r_scause() == 13 || r_scause() == 15){
    // Page fault (13 = load page fault, 15 = store/AMO page fault)
    uint64 va = r_stval();
    
    // Check if this is a write to a read-only mmap region
    if(r_scause() == 15){
      // Store page fault - check if we have write permission
      struct vma *v = 0;
      for(int i = 0; i < NVMA; i++){
        if(p->vmas[i].used && va >= p->vmas[i].addr &&
           va < p->vmas[i].addr + p->vmas[i].length){
          v = &p->vmas[i];
          break;
        }
      }
      if(v && !(v->prot & PROT_WRITE)){
        // Writing to read-only mmap region - kill the process
        printf("usertrap(): unexpected scause 0x%lx pid=%d\n", r_scause(), p->pid);
        printf("            sepc=0x%lx stval=0x%lx\n", r_sepc(), r_stval());
        setkilled(p);
        goto done;
      }
    }
    
    // Try to handle as mmap page fault
    if(mmap_fault(va) < 0){
      printf("usertrap(): unexpected scause 0x%lx pid=%d\n", r_scause(), p->pid);
      printf("            sepc=0x%lx stval=0x%lx\n", r_sepc(), r_stval());
      setkilled(p);
    }
  }
```

Added `done:` label before the `if(killed(p))` check at the end.

---

## 8. kernel/proc.c

Added includes:

```c
#include "fcntl.h"
#include "sleeplock.h"
#include "fs.h"
#include "file.h"
```

Modified allocproc() - added VMA initialization at the end before return:

```c
  // Initialize VMAs as unused
  for(int i = 0; i < NVMA; i++){
    p->vmas[i].used = 0;
    p->vmas[i].f = 0;
  }
```

Modified freeproc() - added VMA cleanup at the end:

```c
  // Clear VMAs (should already be cleaned up in exit, but reset just in case)
  for(int i = 0; i < NVMA; i++){
    p->vmas[i].used = 0;
    p->vmas[i].f = 0;
  }
```

Modified exit() - added VMA cleanup at the beginning (before closing open files):

```c
  // Clean up mmap'd regions
  for(int i = 0; i < NVMA; i++){
    if(p->vmas[i].used){
      struct vma *v = &p->vmas[i];
      
      // Write back dirty pages if MAP_SHARED
      if((v->flags & MAP_SHARED) && v->f->writable){
        for(uint64 a = v->addr; a < v->addr + v->length; a += PGSIZE){
          pte_t *pte = walk(p->pagetable, a, 0);
          if(pte && (*pte & PTE_V)){
            uint64 pa = PTE2PA(*pte);
            uint64 file_offset = v->offset + (a - v->addr);
            
            ilock(v->f->ip);
            int n = PGSIZE;
            if(file_offset + n > v->f->ip->size)
              n = v->f->ip->size - file_offset;
            if(n > 0){
              int max = ((MAXOPBLOCKS-1-1-2) / 2) * BSIZE;
              int j = 0;
              while(j < n){
                int n1 = n - j;
                if(n1 > max)
                  n1 = max;
                begin_op();
                writei(v->f->ip, 0, pa + j, file_offset + j, n1);
                end_op();
                j += n1;
              }
            }
            iunlock(v->f->ip);
          }
        }
      }
      
      // Unmap pages and free physical memory
      for(uint64 a = v->addr; a < v->addr + v->length; a += PGSIZE){
        pte_t *pte = walk(p->pagetable, a, 0);
        if(pte && (*pte & PTE_V)){
          uint64 pa = PTE2PA(*pte);
          kfree((void*)pa);
          *pte = 0;
        }
      }
      
      // Close the file
      fileclose(v->f);
      v->f = 0;
      v->used = 0;
    }
  }
```

Modified fork() - added VMA copying after copying open file descriptors:

```c
  // Copy VMA mappings from parent to child
  for(i = 0; i < NVMA; i++){
    if(p->vmas[i].used){
      np->vmas[i] = p->vmas[i];
      // Increment file reference count
      filedup(p->vmas[i].f);
      
      // Copy the actual pages that have been allocated
      for(uint64 a = p->vmas[i].addr; a < p->vmas[i].addr + p->vmas[i].length; a += PGSIZE){
        pte_t *pte = walk(p->pagetable, a, 0);
        if(pte && (*pte & PTE_V)){
          uint64 pa = PTE2PA(*pte);
          uint flags = PTE_FLAGS(*pte);
          
          // Allocate a new page for the child
          char *mem = kalloc();
          if(mem == 0){
            // Clean up on failure - close duplicated files and unmap pages
            for(int j = 0; j <= i; j++){
              if(np->vmas[j].used){
                fileclose(np->vmas[j].f);
                np->vmas[j].f = 0;
                np->vmas[j].used = 0;
              }
            }
            freeproc(np);
            release(&np->lock);
            return -1;
          }
          memmove(mem, (char*)pa, PGSIZE);
          
          // Map the page in the child's page table
          if(mappages(np->pagetable, a, PGSIZE, (uint64)mem, flags) != 0){
            kfree(mem);
            for(int j = 0; j <= i; j++){
              if(np->vmas[j].used){
                fileclose(np->vmas[j].f);
                np->vmas[j].f = 0;
                np->vmas[j].used = 0;
              }
            }
            freeproc(np);
            release(&np->lock);
            return -1;
          }
        }
      }
    }
  }
```

---

## Summary

| File | Changes |
|------|---------|
| `kernel/syscall.h` | Added `SYS_mmap` (22) and `SYS_munmap` (23) |
| `kernel/syscall.c` | Added extern prototypes and dispatch table entries |
| `user/user.h` | Added `mmap()` and `munmap()` declarations |
| `user/usys.pl` | Added syscall stub entries |
| `kernel/proc.h` | Added `struct vma` and `vmas[NVMA]` to `struct proc` |
| `kernel/sysfile.c` | Added `sys_mmap()`, `sys_munmap()`, `vma_writeback()` |
| `kernel/trap.c` | Added `mmap_fault()` and page fault handling in `usertrap()` |
| `kernel/proc.c` | Modified `allocproc()`, `freeproc()`, `exit()`, `fork()` |

