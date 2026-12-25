/* operator new and delete on ge_malloc(). libgme allocates its objects    */
/* with new (std::nothrow) and checks the result, so nothing here throws. */
/* There is no throwing operator new on purpose: using it fails the link. */

#include <new>
#include <cstddef>
#include "ge_rt.h"

void *operator new(std::size_t size, const std::nothrow_t &) noexcept { return ge_malloc(size); }
void *operator new[](std::size_t size, const std::nothrow_t &) noexcept { return ge_malloc(size); }
void operator delete(void *ptr) noexcept { ge_free(ptr); }
void operator delete[](void *ptr) noexcept { ge_free(ptr); }
void operator delete(void *ptr, std::size_t) noexcept { ge_free(ptr); }
void operator delete[](void *ptr, std::size_t) noexcept { ge_free(ptr); }
void operator delete(void *ptr, const std::nothrow_t &) noexcept { ge_free(ptr); }
void operator delete[](void *ptr, const std::nothrow_t &) noexcept { ge_free(ptr); }
