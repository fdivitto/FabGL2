#pragma once
#include <stdlib.h>
#define MALLOC_CAP_SPIRAM   1
#define MALLOC_CAP_8BIT     2
#define MALLOC_CAP_INTERNAL 4
inline void * heap_caps_malloc(size_t size, int)            { return malloc(size); }
inline void * heap_caps_calloc(size_t n, size_t size, int)  { return calloc(n, size); }
inline void * heap_caps_realloc(void * p, size_t size, int) { return realloc(p, size); }
inline void   heap_caps_free(void * p)                      { free(p); }
inline size_t heap_caps_get_free_size(int)                  { return 8 * 1024 * 1024; }
