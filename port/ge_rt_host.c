/* ge_rt.h for the host tests. With GE_GUARD every block ends at a page  */
/* that can't be touched, so reading or writing past its end crashes.    */

#define _DEFAULT_SOURCE
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <sys/mman.h>
#include <unistd.h>

#include "ge_rt.h"

static long live;
static unsigned long allocs, fail_at;

long ge_rt_live(void) { return live; }
unsigned long ge_rt_allocs(void) { return allocs; }
void ge_rt_fail(unsigned long n) { fail_at = n; }

/* { start of the mapping, its size, block size } just before each block */

typedef struct { void *map; size_t mapsize, size; } head;

void *ge_malloc(size_t size)
{
   unsigned char *base, *p;
   size_t mapsize = 0;
   head h;

   allocs++;
   if (fail_at && (--fail_at == 0)) return NULL;
   if (size > 0x40000000) return NULL;

#ifdef GE_GUARD
   size_t page = (size_t)sysconf(_SC_PAGESIZE), room, align = 16;

   /* right at the guard page: a block is as aligned as its size allows */
   while (size & (align - 1)) align >>= 1;
   room = (size + align - 1) & ~(align - 1);

   mapsize = ((room + sizeof(head) + page - 1) / page + 1) * page;
   base = mmap(NULL, mapsize, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
   if (base == MAP_FAILED) return NULL;
   mprotect(base + mapsize - page, page, PROT_NONE);
   p = base + mapsize - page - room;
#else
   if (!(base = malloc(size + 32))) return NULL;
   p = base + 32;
#endif
   memset(p, 0xA5, size);        /* uninitialized memory isn't zero */
   h.map = base; h.mapsize = mapsize; h.size = size;
   memcpy(p - sizeof(h), &h, sizeof(h));
   live++;
   return p;
}

void ge_free(void *ptr)
{
   head h;

   if (!ptr) return;
   memcpy(&h, (unsigned char*)ptr - sizeof(h), sizeof(h));
   live--;
#ifdef GE_GUARD
   munmap(h.map, h.mapsize);
#else
   free(h.map);
#endif
}

void *ge_calloc(size_t n, size_t size)
{
   void *p;

   if (size && (n > (size_t)-1 / size)) return NULL;
   if ((p = ge_malloc(n * size))) memset(p, 0, n * size);
   return p;
}

void *ge_realloc(void *ptr, size_t size)
{
   head h;
   void *p;

   if (!ptr) return ge_malloc(size);
   if (!size) { ge_free(ptr); return NULL; }
   memcpy(&h, (unsigned char*)ptr - sizeof(h), sizeof(h));
   if (!(p = ge_malloc(size))) return NULL;
   memcpy(p, ptr, (h.size < size) ? h.size : size);
   ge_free(ptr);
   return p;
}
