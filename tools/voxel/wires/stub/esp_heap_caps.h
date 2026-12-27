#pragma once
#include <stddef.h>
#include <stdint.h>
#define MALLOC_CAP_DMA 1
#define MALLOC_CAP_INTERNAL 2
#define MALLOC_CAP_8BIT 4
#define MALLOC_CAP_SPIRAM 8
void*  heap_caps_malloc(size_t n, uint32_t caps);
void*  heap_caps_calloc(size_t n, size_t size, uint32_t caps);
void*  heap_caps_aligned_alloc(size_t to, size_t n, uint32_t caps);
void*  heap_caps_aligned_calloc(size_t to, size_t n, size_t size, uint32_t caps);
void   heap_caps_free(void* p);
size_t heap_caps_get_free_size(uint32_t caps);
size_t heap_caps_get_allocated_size(void* p);
