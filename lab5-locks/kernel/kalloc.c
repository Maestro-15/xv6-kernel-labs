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

// struct {
//   struct spinlock lock;
//   struct run *freelist;
// } kmem;


// My Code.

struct kmem_list {
  struct spinlock lock;
  struct run *freelist;
};

// // one freelist per CPU; lock names must start with "kmem"
// static const char *kmem_names[NCPU] = {
//   "kmem0","kmem1","kmem2","kmem3","kmem4","kmem5","kmem6","kmem7"
// };

// My Code.
// one freelist per CPU; lock names must start with "kmem"
static const char *kmem_names[NCPU] = {
  "kmem0","kmem1","kmem2","kmem3","kmem4","kmem5","kmem6","kmem7"
};

struct kmem_list kmem[NCPU];

// steal a tiny batch to keep test3 contention down
#define BLOCK 1

struct run *
kalloc_from_list(struct kmem_list *k)
{
  struct run *r = k->freelist;
  if (r){
    k->freelist = r->next;
  }
  return r;
}

// void
// kinit()
// {
//   initlock(&kmem.lock, "kmem");
//   freerange(end, (void*)PHYSTOP);
// }

// My Code.

void
kinit(void)
{
  for (int i = 0; i < NCPU; i++) {
    initlock(&kmem[i].lock, (char*)kmem_names[i]);
    kmem[i].freelist = 0;
  }
  freerange(end, (void*)PHYSTOP);
}

// void
// freerange(void *pa_start, void *pa_end)
// {
//   char *p;
//   p = (char*)PGROUNDUP((uint64)pa_start);
//   for(; p + PGSIZE <= (char*)pa_end; p += PGSIZE)
//     kfree(p);
// }

// My Code.
void
freerange(void *pa_start, void *pa_end)
{
  char *p = (char*)PGROUNDUP((uint64)pa_start);
  for (; p + PGSIZE <= (char*)pa_end; p += PGSIZE){
    kfree(p);
  }
}

// // Free the page of physical memory pointed at by pa,
// // which normally should have been returned by a
// // call to kalloc().  (The exception is when
// // initializing the allocator; see kinit above.)
// void
// kfree(void *pa)
// {
//   struct run *r;

//   if(((uint64)pa % PGSIZE) != 0 || (char*)pa < end || (uint64)pa >= PHYSTOP)
//     panic("kfree");

//   // Fill with junk to catch dangling refs.
//   memset(pa, 1, PGSIZE);

//   r = (struct run*)pa;

//   acquire(&kmem.lock);
//   r->next = kmem.freelist;
//   kmem.freelist = r;
//   release(&kmem.lock);
// }


// My Code.

void
kfree(void *pa)
{
  if(((uint64)pa % PGSIZE) != 0 || (char*)pa < end || (uint64)pa >= PHYSTOP){
    panic("kfree");
  }

  memset(pa, 1, PGSIZE);
  struct run *r = (struct run*)pa;

  push_off();
  int id = cpuid();
  acquire(&kmem[id].lock);
  pop_off();

  r->next = kmem[id].freelist;
  kmem[id].freelist = r;
  release(&kmem[id].lock);
}

// // Allocate one 4096-byte page of physical memory.
// // Returns a pointer that the kernel can use.
// // Returns 0 if the memory cannot be allocated.
// void *
// kalloc(void)
// {
//   struct run *r;

//   acquire(&kmem.lock);
//   r = kmem.freelist;
//   if(r)
//     kmem.freelist = r->next;
//   release(&kmem.lock);

//   if(r)
//     memset((char*)r, 5, PGSIZE); // fill with junk
//   return (void*)r;
// }


// My Code.

void *
kalloc(void)
{
  struct run *r = 0;

  // We try the local CPU first.
  push_off();
  int id = cpuid();
  acquire(&kmem[id].lock);
  pop_off();

  r = kalloc_from_list(&kmem[id]);
  release(&kmem[id].lock);

  if (r == 0) {
    // If the local list empty, we borrow one page from another CPU, and rotate the CPUS that we take them from.
    for (int off = 1; off < NCPU && r == 0; off++) {
      int j = (id + off) % NCPU;  // We borrow from the CPUs in a round-robin order.
      if (j == id) continue;

      acquire(&kmem[j].lock);
      struct run *s = kalloc_from_list(&kmem[j]);
      release(&kmem[j].lock);

      if (s) {
        r = s;  // If we get one, we can stop searching.
        break;
      }
    }
}

  if (r){
    memset((char*)r, 5, PGSIZE);
  }
  return (void*)r;
}
