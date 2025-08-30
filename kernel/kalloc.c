// Physical memory allocator, for user processes,
// kernel stacks, page-table pages,
// and pipe buffers. Allocates whole 4096-byte pages.
#define PA2IDX(pa) (((uint64)pa) >> 12)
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
struct
{
  struct spinlock lock;
  int count[PGROUNDUP(PHYSTOP) / PGSIZE];
}mem_ref;
//增加计数
void
increase_rc(void *pa)
{
  acquire(&mem_ref.lock);
  mem_ref.count[PA2IDX(pa)]++;
  release(&mem_ref.lock);
}
//减少计数
void
decrease_rc(void *pa)
{
  acquire(&mem_ref.lock);
  mem_ref.count[PA2IDX(pa)]--;
  release(&mem_ref.lock);
}
//获取计数
int
get_rc(void *pa)
{
  acquire(&mem_ref.lock);
  int rc = mem_ref.count[PA2IDX(pa)];
  release(&mem_ref.lock);
  return rc;
}

void
kinit()
{
  initlock(&kmem.lock, "kmem");
  acquire(&kmem.lock);
  
  //将计数都初始化为0
  for (int i = 0; i < PGROUNDUP(PHYSTOP) / PGSIZE; i++)
    mem_ref.count[i] = 0;
  release(&kmem.lock);
  initlock(&kmem.lock, "kmem");

  freerange(end, (void*)PHYSTOP);
}

void
freerange(void *pa_start, void *pa_end)
{
  char *p;
  p = (char*)PGROUNDUP((uint64)pa_start);
  for(; p + PGSIZE <= (char*)pa_end; p += PGSIZE){
    increase_rc((void*)p);
    kfree(p);
  }
}

// Free the page of physical memory pointed at by v,
// which normally should have been returned by a
// call to kalloc().  (The exception is when
// initializing the allocator; see kinit above.)
void
kfree(void *pa)
{
  struct run *r;

  if(((uint64)pa % PGSIZE) != 0 || (char*)pa < end || (uint64)pa >= PHYSTOP)
    panic("kfree");

  decrease_rc(pa);  //每调用一次就减少一次计数
  if (get_rc(pa) > 0) //如果计数没有到0，还是返回，不会销毁
    return;
  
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
  if(r){
    kmem.freelist = r->next;
  }
  release(&kmem.lock);

  if(r){
    memset((char*)r, 5, PGSIZE); // fill with junk
    increase_rc((void*)r);  //增加一个计数
  }
    
  return (void*)r;
}

