// Physical memory allocator, for user processes,
// kernel stacks, page-table pages,
// and pipe buffers. Allocates whole 4096-byte pages.

#include "types.h"
#include "param.h"
#include "memlayout.h"
#include "spinlock.h"
#include "riscv.h"
#include "defs.h"
#define SUPERPOOL_N   60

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


struct {
  struct spinlock lock;
  struct run *superlist;
} kmem2m;

void
kinit()
{
  initlock(&kmem.lock, "kmem");
  initlock(&kmem2m.lock, "kmem2m");
  uint64 start = PGROUNDUP((uint64)end);
  uint64 super_start = SUPERPGROUNDUP(start);
  uint64 super_end   = super_start + (uint64)SUPERPOOL_N * SUPERPGSIZE;

  if (super_end > PHYSTOP)
    super_end = SUPERPGROUNDDOWN(PHYSTOP);


  if (start < super_start)
    freerange((void*)start, (void*)super_start);


  acquire(&kmem2m.lock);
  kmem2m.superlist = 0;
  for (uint64 a = super_start; a + SUPERPGSIZE <= super_end; a += SUPERPGSIZE) {
    struct run *r = (struct run*)a;
    r->next = kmem2m.superlist;
    kmem2m.superlist = r;
  }
  release(&kmem2m.lock);


  if (super_end < PHYSTOP)
    freerange((void*)super_end, (void*)PHYSTOP);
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

  // Fill with junk to catch dangling refs.
  memset(pa, 1, PGSIZE);

  r = (struct run*)pa;

  acquire(&kmem.lock);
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
  }
  release(&kmem.lock);

  if (r) {
    memset((char*)r, 5, PGSIZE); // fill with junk
  }
  return (void*)r;
}

//superpage stuff
void*
superalloc(void)
{
  acquire(&kmem2m.lock);
  struct run *r = kmem2m.superlist;
  if (r)
    kmem2m.superlist = r->next;
  release(&kmem2m.lock);
  if (r)
    memset((void*)r, 0, SUPERPGSIZE);
  return (void*)r;
}

void
superfree(void *pa)
{
  if (((uint64)pa % SUPERPGSIZE) != 0 || (uint64)pa < (uint64)end || (uint64)pa >= PHYSTOP)
    panic("superfree");

  memset(pa, 1, SUPERPGSIZE);

  acquire(&kmem2m.lock);
  struct run *r = (struct run*)pa;
  r->next = kmem2m.superlist;
  kmem2m.superlist = r;
  release(&kmem2m.lock);
}
