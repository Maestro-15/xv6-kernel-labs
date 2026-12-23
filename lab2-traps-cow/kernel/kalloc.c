// Physical memory allocator, for user processes,
// kernel stacks, page-table pages,
// and pipe buffers. Allocates whole 4096-byte pages.

#include "types.h"
#include "param.h"
#include "memlayout.h"
#include "spinlock.h"
#include "riscv.h"
#include "defs.h"

void freerange(void *pa_start, void *pa_end);

extern char end[]; // first address after kernel.
                   // defined by kernel.ld.

struct run {
  struct run *next;
};

struct {
  struct spinlock lock;
  struct run *freelist;
} kmem;


//for keeping the count of a page used in lab2
#define PA2IDX(pa)   ((((uint64)(pa)) - KERNBASE) >> PGSHIFT)
#define NPAGES       (((uint64)PHYSTOP - (uint64)KERNBASE) >> PGSHIFT)

static int refcnt[NPAGES];

// Increment reference count for a physical page (pa must be page-aligned).
void
krefinc(uint64 pa)
{
  acquire(&kmem.lock);
  refcnt[PA2IDX(pa)]++;
  release(&kmem.lock);
}

// Decrement reference count; return new value (>=0).
int
krefdec(uint64 pa)
{
  acquire(&kmem.lock);
  int *p = &refcnt[PA2IDX(pa)];
  int v = *p > 0 ? --(*p) : 0;   // don't underflow during init frees
  release(&kmem.lock);
  return v;
}

//end of lab 2

void
kinit()
{
  initlock(&kmem.lock, "kmem");
  freerange(end, (void*)PHYSTOP);
}

void
freerange(void *pa_start, void *pa_end)
{
  char *p;
  p = (char*)PGROUNDUP((uint64)pa_start);
  for(; p + PGSIZE <= (char*)pa_end; p += PGSIZE) {
    kfree(p);
  }
}

// Free the page of physical memory pointed at by pa,
// which normally should have been returned by a
// call to kalloc().  (The exception is when
// initializing the allocator; see kinit above.)
void
kfree(void *pa)
{
  struct run *r;

  if(((uint64)pa % PGSIZE) != 0 || (char*)pa < end || (uint64)pa >= PHYSTOP)
    panic("kfree");

  acquire(&kmem.lock);

  int idx = PA2IDX((uint64)pa);
  int c = refcnt[idx];

  if(c > 1){
    // Page is shared; just drop one reference.
    refcnt[idx] = c - 1;
    release(&kmem.lock);
    return;
  }

  refcnt[idx] = 0;
  // Fill with junk to catch dangling refs.
  memset(pa, 1, PGSIZE);

  r = (struct run*)pa;

  r->next = kmem.freelist;
  kmem.freelist = r;
  release(&kmem.lock);
}

// Allocate one 4096-byte page of physical memory.
// Returns a pointer that the kernel can use.
// Returns 0 if the memory cannot be allocated.
void *
kalloc(void)
{
  struct run *r;

  acquire(&kmem.lock);
  r = kmem.freelist;
  if (r) {
    kmem.freelist = r->next;
    refcnt[PA2IDX((uint64)r)] = 1;
  }
  release(&kmem.lock);

  if (r) {
    memset((char*)r, 5, PGSIZE); // fill with junk
  }
  return (void*)r;
}
