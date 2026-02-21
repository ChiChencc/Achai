#include "json_allocator.h"
#include "mempool.h"
#include <stdlib.h>
#include <string.h>
#include "logger.h"

#define ALLOC_MAGIC_MALLOC   0xDEADBEEF
#define ALLOC_MAGIC_POOL_32  0xCAFE0032
#define ALLOC_MAGIC_POOL_64  0xCAFE0064
#define ALLOC_MAGIC_POOL_128 0xCAFE0128

typedef struct {
    unsigned int magic;
    unsigned int padding; // Ensure alignment (8 bytes total)
} AllocHeader;

// Define pool block sizes (Total size including header)
#define BLOCK_SIZE_32  32
#define BLOCK_SIZE_64  64
#define BLOCK_SIZE_128 128

// Calculate max payload size for each pool
#define MAX_PAYLOAD_32  (BLOCK_SIZE_32 - sizeof(AllocHeader))
#define MAX_PAYLOAD_64  (BLOCK_SIZE_64 - sizeof(AllocHeader))
#define MAX_PAYLOAD_128 (BLOCK_SIZE_128 - sizeof(AllocHeader))

static MemPool pool_32;
static MemPool pool_64;
static MemPool pool_128;
static int is_initialized = 0;

void json_allocator_init(void) {
    if (is_initialized) return;

    // Initialize pools with different sizes
    // Pool 32: For small keys/strings (<= 24 bytes)
    if (mempool_init(&pool_32, BLOCK_SIZE_32, 2048) != 0) {
        LOG_E("Failed to init pool_32");
    }

    // Pool 64: For cJSON structs (usually 56-64 bytes) and medium strings
    if (mempool_init(&pool_64, BLOCK_SIZE_64, 4096) != 0) {
        LOG_E("Failed to init pool_64");
    }

    // Pool 128: For larger strings
    if (mempool_init(&pool_128, BLOCK_SIZE_128, 1024) != 0) {
        LOG_E("Failed to init pool_128");
    }

    is_initialized = 1;
    LOG_I("JSON Allocator initialized (Tiered Pools: 32B, 64B, 128B)");
}

void json_allocator_cleanup(void) {
    if (!is_initialized) return;
    mempool_destroy(&pool_32);
    mempool_destroy(&pool_64);
    mempool_destroy(&pool_128);
    is_initialized = 0;
}

void* json_malloc(size_t sz) {
    if (!is_initialized) {
        LOG_W("json_malloc called before init! Size: %zu", sz);
        return malloc(sz);
    }

    size_t total_size = sz + sizeof(AllocHeader);
    void* block = NULL;
    unsigned int magic = 0;

    // Try to fit in pools
    if (total_size <= BLOCK_SIZE_32) {
        block = mempool_alloc(&pool_32);
        magic = ALLOC_MAGIC_POOL_32;
    } else if (total_size <= BLOCK_SIZE_64) {
        block = mempool_alloc(&pool_64);
        magic = ALLOC_MAGIC_POOL_64;
    } else if (total_size <= BLOCK_SIZE_128) {
        block = mempool_alloc(&pool_128);
        magic = ALLOC_MAGIC_POOL_128;
    }

    // If pool alloc succeeded
    if (block) {
        AllocHeader* h = (AllocHeader*)block;
        h->magic = magic;
        return (char*)block + sizeof(AllocHeader);
    }

    // Fallback to system malloc
    // Either size is too big, or pools are exhausted (though mempool expands)
    void* ptr = malloc(total_size);
    if (!ptr) return NULL;

    AllocHeader* h = (AllocHeader*)ptr;
    h->magic = ALLOC_MAGIC_MALLOC;
    return (char*)ptr + sizeof(AllocHeader);
}

void json_free(void* ptr) {
    if (!ptr) return;

    if (!is_initialized) {
        free(ptr);
        return;
    }

    // Get header
    AllocHeader* h = (AllocHeader*)((char*)ptr - sizeof(AllocHeader));

    switch (h->magic) {
        case ALLOC_MAGIC_POOL_32:
            mempool_free(&pool_32, h);
            break;
        case ALLOC_MAGIC_POOL_64:
            mempool_free(&pool_64, h);
            break;
        case ALLOC_MAGIC_POOL_128:
            mempool_free(&pool_128, h);
            break;
        case ALLOC_MAGIC_MALLOC:
            free(h);
            break;
        default:
            LOG_W("json_free: Invalid magic 0x%x at %p. Falling back to raw free.", h->magic, ptr);
            // Dangerous fallback, but better than instant crash in prod?
            // In dev, maybe we should abort()
            free(ptr); 
            break;
    }
}

void json_allocator_stats(size_t* total_allocated, size_t* active_count) {
    size_t t = 0, a = 0;
    size_t t_tmp, a_tmp;

    if (is_initialized) {
        mempool_stats(&pool_32, &t_tmp, &a_tmp); t += t_tmp; a += a_tmp;
        mempool_stats(&pool_64, &t_tmp, &a_tmp); t += t_tmp; a += a_tmp;
        mempool_stats(&pool_128, &t_tmp, &a_tmp); t += t_tmp; a += a_tmp;
    }

    if (total_allocated) *total_allocated = t;
    if (active_count) *active_count = a;
}

