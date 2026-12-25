/*
->==================================================<-
->= gme.demuxer - (C) 2026 OnyxSoft                =<-
->==================================================<-
->= File     : ge_libc_morphos.c                   =<-
->==================================================<-

The C library functions libgme and the engine use, for a class linked
without a C library, from sidplay.demuxer. Maths functions come from
libnix's libc.a (the makefile checks nothing else is taken from it).

Compile with -fno-builtin -fno-tree-loop-distribute-patterns, or GCC may
turn the loops below into calls to themselves.
*/

#define __NOLIBBASE__

#include <proto/exec.h>
#include <exec/alerts.h>
#include <stddef.h>
#include <stdio.h>

extern struct Library *SysBase;

/* std::nothrow, else in libstdc++ */
const char _ZSt7nothrow[1] = { 0 };

void *memcpy(void *dest, const void *src, size_t n)
{
   if (n) CopyMem((APTR)src, dest, n);
   return dest;
}

void *memmove(void *dest, const void *src, size_t n)
{
   unsigned char *d = dest;
   const unsigned char *s = src;

   if (d < s) while (n--) *d++ = *s++;
   else
   {
      d += n;
      s += n;
      while (n--) *--d = *--s;
   }
   return dest;
}

void *memset(void *dest, int c, size_t n)
{
   unsigned char *d = dest;
   unsigned long v = (unsigned char)c * 0x01010101UL;

   for (; n && ((unsigned long)d & 3); n--) *d++ = (unsigned char)c;
   for (; n >= 16; n -= 16, d += 16)
   {
      ((unsigned long*)d)[0] = v;
      ((unsigned long*)d)[1] = v;
      ((unsigned long*)d)[2] = v;
      ((unsigned long*)d)[3] = v;
   }
   while (n--) *d++ = (unsigned char)c;
   return dest;
}

int memcmp(const void *a, const void *b, size_t n)
{
   const unsigned char *p = a, *q = b;

   for (; n; n--, p++, q++)
   {
      if (*p != *q) return *p - *q;
   }
   return 0;
}

size_t strlen(const char *s)
{
   const char *p = s;

   while (*p) p++;
   return p - s;
}

int strcmp(const char *a, const char *b)
{
   while (*a && (*a == *b)) a++, b++;
   return (unsigned char)*a - (unsigned char)*b;
}

int strncmp(const char *a, const char *b, size_t n)
{
   for (; n; n--, a++, b++)
   {
      if ((*a != *b) || !*a) return (unsigned char)*a - (unsigned char)*b;
   }
   return 0;
}

char *strcpy(char *dest, const char *src)
{
   char *d = dest;

   while ((*d++ = *src++)) ;
   return dest;
}

char *strncpy(char *dest, const char *src, size_t n)
{
   char *d = dest;

   for (; n && *src; n--) *d++ = *src++;
   while (n--) *d++ = 0;
   return dest;
}

/* A pure virtual function called: a bug, and stopping is safer than going on. */

void __cxa_pure_virtual(void)
{
   Alert(AN_Unknown | AG_BadParm);
   for (;;) Wait(0);
}

/* stdio: only for libgme's Std_File_Reader, loading by file name, which */
/* nothing here calls. There are no files to open.                       */

FILE *fopen(const char *name, const char *mode) { (void)name; (void)mode; return NULL; }
int fclose(FILE *f) { (void)f; return 0; }
size_t fread(void *p, size_t size, size_t n, FILE *f) { (void)p; (void)size; (void)n; (void)f; return 0; }
int fseek(FILE *f, long pos, int mode) { (void)f; (void)pos; (void)mode; return -1; }
long ftell(FILE *f) { (void)f; return -1; }
int (feof)(FILE *f) { (void)f; return 1; }
