/* ge_rt.h on exec.library. Each block starts with its size, for realloc(). */

#include <exec/memory.h>
#include <proto/exec.h>
#include <string.h>

#include "ge_rt.h"

#define HEAD 16                  /* keeps the alignment of AllocVec() */

void *ge_malloc(size_t size)
{
   unsigned char *p;

   if (size > 0x7FFFFFFFUL - HEAD) return NULL;
   if (!(p = AllocVec(size + HEAD, MEMF_ANY))) return NULL;
   *(size_t*)p = size;
   return p + HEAD;
}

void *ge_calloc(size_t n, size_t size)
{
   void *p;

   if (size && (n > (size_t)-1 / size)) return NULL;
   if ((p = ge_malloc(n * size))) memset(p, 0, n * size);
   return p;
}

void ge_free(void *ptr)
{
   if (ptr) FreeVec((unsigned char*)ptr - HEAD);
}

void *ge_realloc(void *ptr, size_t size)
{
   size_t old;
   void *p;

   if (!ptr) return ge_malloc(size);
   if (!size)
   {
      ge_free(ptr);
      return NULL;
   }

   old = *(size_t*)((unsigned char*)ptr - HEAD);
   if (!(p = ge_malloc(size))) return NULL;
   memcpy(p, ptr, (old < size) ? old : size);
   ge_free(ptr);
   return p;
}
