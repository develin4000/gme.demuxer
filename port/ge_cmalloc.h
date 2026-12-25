/* Included before every libgme source file (-include): its malloc() etc. */
/* and snprintf() become ours. The system headers come first, so they     */
/* aren't changed.                                                        */

#ifndef GE_CMALLOC_H
#define GE_CMALLOC_H

#ifdef __cplusplus
#include <cstdlib>
#include <new>
#include <algorithm>
#endif
#include <stdlib.h>
#include <stdio.h>
#include "ge_rt.h"

#define malloc(size)       ge_malloc(size)
#define calloc(n, size)    ge_calloc(n, size)
#define realloc(ptr, size) ge_realloc(ptr, size)
#define free(ptr)          ge_free(ptr)
#define snprintf           ge_snprintf

#endif
