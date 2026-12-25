/*
->==================================================<-
->= gme.demuxer - (C) 2026 OnyxSoft                =<-
->==================================================<-
->= File     : ge_rt.h                             =<-
->==================================================<-

Memory for libgme: exec.library in the class, the C library in the host
tests. Blocks belong to no task: one task may open a player and another
close it. Without memory they return NULL, which libgme checks for.
*/

#ifndef GE_RT_H
#define GE_RT_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

void *ge_malloc(size_t size);
void *ge_calloc(size_t n, size_t size);
void *ge_realloc(void *ptr, size_t size);
void ge_free(void *ptr);

/* Knows %d, %u and %s, with a width and leading zeros: what Sp2_Emu.cpp uses. */
int ge_snprintf(char *dest, size_t size, const char *fmt, ...);

#ifndef __MORPHOS__
/* For the tests: blocks not freed yet, allocations made so far, and make */
/* the n:th allocation from now fail (0: none fails).                     */
long ge_rt_live(void);
unsigned long ge_rt_allocs(void);
void ge_rt_fail(unsigned long n);
#endif

#ifdef __cplusplus
}
#endif

#endif
