#ifndef JSON_ALLOCATOR_H
#define JSON_ALLOCATOR_H

#include <stddef.h>
#include "cJSON.h"

// Initialize the JSON allocator (mempool)
void json_allocator_init(void);

// Clean up the JSON allocator
void json_allocator_cleanup(void);

// Custom malloc for cJSON
void* json_malloc(size_t sz);

// Custom free for cJSON
void json_free(void* ptr);

// Helper to get stats
void json_allocator_stats(size_t* total_allocated, size_t* active_count);

#endif
