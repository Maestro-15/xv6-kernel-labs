// Buffer cache.
//
// The buffer cache is a linked list of buf structures holding
// cached copies of disk block contents.  Caching disk blocks
// in memory reduces the number of disk reads and also provides
// a synchronization point for disk blocks used by multiple processes.
//
// Interface:
// * To get a buffer for a particular disk block, call bread.
// * After changing buffer data, call bwrite to write it to disk.
// * When done with the buffer, call brelse.
// * Do not use the buffer after calling brelse.
// * Only one process at a time can use a buffer,
//     so do not keep them longer than necessary.


#include "types.h"
#include "param.h"
#include "spinlock.h"
#include "sleeplock.h"
#include "riscv.h"
#include "defs.h"
#include "fs.h"
#include "buf.h"

#define NBUCKET 31

int
bufhash(uint dev, uint blockno)
{
  return (dev ^ blockno) % NBUCKET;
}

struct bucket {
  struct spinlock lock;
  struct buf *head;
};

struct {
  struct spinlock lock;
  struct buf buf[NBUF];
  struct bucket buckets[NBUCKET];
} bcache;

void
binit(void)
{
  struct buf *b;

  initlock(&bcache.lock, "bcache");
  for(int i = 0; i < NBUCKET; i++){
    initlock(&bcache.buckets[i].lock, "bcache.bucket");
    bcache.buckets[i].head = 0;
  }

  for(b = bcache.buf; b < bcache.buf+NBUF; b++){
    initsleeplock(&b->lock, "buffer");
    b->valid = 0;
    b->refcnt = 0;
    b->dev = 0;
    b->blockno = 0;
  }
  acquire(&bcache.buckets[0].lock);
  for(b = bcache.buf; b < bcache.buf+NBUF; b++){
    b->next = bcache.buckets[0].head;
    bcache.buckets[0].head = b;
  }
  release(&bcache.buckets[0].lock);
}

struct buf*
bget(uint dev, uint blockno)
{
  struct buf *b;
  int h = bufhash(dev, blockno);

  acquire(&bcache.buckets[h].lock);
  for(b = bcache.buckets[h].head; b != 0; b = b->next){
    if(b->dev == dev && b->blockno == blockno){
      b->refcnt++;
      release(&bcache.buckets[h].lock);
      acquiresleep(&b->lock);
      return b;
    }
  }
  release(&bcache.buckets[h].lock);

  acquire(&bcache.lock);

  acquire(&bcache.buckets[h].lock);
  for(b = bcache.buckets[h].head; b != 0; b = b->next){
    if(b->dev == dev && b->blockno == blockno){
      b->refcnt++;
      release(&bcache.buckets[h].lock);
      release(&bcache.lock);
      acquiresleep(&b->lock);
      return b;
    }
  }
  release(&bcache.buckets[h].lock);

  struct buf *victim = 0;
  for(int bi = 0; bi < NBUF && victim == 0; bi++){
    struct buf *c = &bcache.buf[bi];
    int ch = bufhash(c->dev, c->blockno);
    acquire(&bcache.buckets[ch].lock);
    if(c->refcnt == 0){
      struct buf **pp = &bcache.buckets[ch].head;
      while(*pp && *pp != c){
        pp = &(*pp)->next;
      }
      if(*pp == c){
        *pp = c->next;
        c->next = 0;
        victim = c;
      }
    }
    release(&bcache.buckets[ch].lock);
  }
  if(victim == 0){
    release(&bcache.lock);
    panic("bget: no buffers");
  }

  // Assign new identity and insert into the destination bucket.
  victim->dev = dev;
  victim->blockno = blockno;
  victim->valid = 0;
  victim->refcnt = 1;

  acquire(&bcache.buckets[h].lock);
  victim->next = bcache.buckets[h].head;
  bcache.buckets[h].head = victim;
  release(&bcache.buckets[h].lock);

  release(&bcache.lock);

  acquiresleep(&victim->lock);
  return victim;
}

// Return a locked buf with the contents of the indicated block.
struct buf*
bread(uint dev, uint blockno)
{
  struct buf *b;

  b = bget(dev, blockno);
  if(!b->valid) {
    virtio_disk_rw(b, 0);
    b->valid = 1;
  }
  return b;
}

// Write b's contents to disk.  Must be locked.
void
bwrite(struct buf *b)
{
  if(!holdingsleep(&b->lock))
    panic("bwrite");
  virtio_disk_rw(b, 1);
}

// Release a locked buffer.
void
brelse(struct buf *b)
{
  if(!holdingsleep(&b->lock))
    panic("brelse");

  releasesleep(&b->lock);

  int h = bufhash(b->dev, b->blockno);
  acquire(&bcache.buckets[h].lock);
  b->refcnt--;
  release(&bcache.buckets[h].lock);
}

void
bpin(struct buf *b) {
  int h = bufhash(b->dev, b->blockno);
  acquire(&bcache.buckets[h].lock);
  b->refcnt++;
  release(&bcache.buckets[h].lock);
}

void
bunpin(struct buf *b) {
  int h = bufhash(b->dev, b->blockno);
  acquire(&bcache.buckets[h].lock);
  b->refcnt--;
  release(&bcache.buckets[h].lock);
}


