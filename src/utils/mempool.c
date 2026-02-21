#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include "mempool.h"
#include "logger.h"

#define MEMPOOL_ALIGNMENT 8

static size_t align_up(size_t size) {
    return (size + MEMPOOL_ALIGNMENT - 1) & ~(MEMPOOL_ALIGNMENT - 1);
}

int mempool_init(MemPool* pool, size_t block_size, size_t chunk_capacity) {
    if (!pool || block_size == 0 || chunk_capacity == 0) return -1;

    // Ensure block size is large enough for the free list pointer
    if (block_size < sizeof(MemNode)) {
        block_size = sizeof(MemNode);
    }
    
    // Align block size
    pool->block_size = align_up(block_size);
    pool->chunk_capacity = chunk_capacity;
    pool->free_list = NULL;
    pool->chunks = NULL;
    pool->total_allocated = 0;
    pool->active_count = 0;

    if (pthread_mutex_init(&pool->lock, NULL) != 0) {
        LOG_E("Failed to initialize mempool mutex");
        return -1;
    }

    return 0;
}

static void* expand_pool(MemPool* pool) {
    size_t chunk_size = pool->chunk_capacity * pool->block_size;
    void* memory = malloc(chunk_size);
    if (!memory) {
        LOG_E("Failed to allocate chunk for mempool");
        return NULL;
    }

    // Create a tracker for this chunk
    MemChunk* chunk_tracker = (MemChunk*)malloc(sizeof(MemChunk));
    if (!chunk_tracker) {
        free(memory);
        LOG_E("Failed to allocate chunk tracker");
        return NULL;
    }
    
    chunk_tracker->memory = memory;
    chunk_tracker->next = pool->chunks;
    pool->chunks = chunk_tracker;

    // Link the new blocks
    char* ptr = (char*)memory;
    for (size_t i = 0; i < pool->chunk_capacity - 1; i++) {
        MemNode* node = (MemNode*)(ptr + i * pool->block_size);
        node->next = (MemNode*)(ptr + (i + 1) * pool->block_size);
    }

    // Last node points to the old free list (usually NULL if empty)
    MemNode* last_node = (MemNode*)(ptr + (pool->chunk_capacity - 1) * pool->block_size);
    last_node->next = pool->free_list;

    // Update free list head
    pool->free_list = (MemNode*)memory;
    
    pool->total_allocated += pool->chunk_capacity;
    
    LOG_D("Mempool expanded: +%zu blocks (size: %zu)", pool->chunk_capacity, pool->block_size);
    return pool->free_list; // Return the new head
}

void* mempool_alloc(MemPool* pool) {
    if (!pool) return NULL;

    pthread_mutex_lock(&pool->lock);

    if (!pool->free_list) {
        if (!expand_pool(pool)) {
            pthread_mutex_unlock(&pool->lock);
            return NULL;
        }
    }

    MemNode* node = pool->free_list;
    pool->free_list = node->next;
    pool->active_count++;

    pthread_mutex_unlock(&pool->lock);

    return (void*)node;
}

void mempool_free(MemPool* pool, void* ptr) {
    if (!pool || !ptr) return;

    pthread_mutex_lock(&pool->lock);

    MemNode* node = (MemNode*)ptr;
    node->next = pool->free_list;
    pool->free_list = node;
    pool->active_count--;

    pthread_mutex_unlock(&pool->lock);
}

void mempool_destroy(MemPool* pool) {
    if (!pool) return;

    pthread_mutex_lock(&pool->lock);

    MemChunk* chunk = pool->chunks;
    while (chunk) {
        MemChunk* next = chunk->next;
        free(chunk->memory); // Free the big block
        free(chunk);         // Free the tracker
        chunk = next;
    }
    
    pool->chunks = NULL;
    pool->free_list = NULL;
    pool->total_allocated = 0;
    pool->active_count = 0;

    pthread_mutex_unlock(&pool->lock);
    pthread_mutex_destroy(&pool->lock);
}

void mempool_stats(MemPool* pool, size_t* total_allocated, size_t* active_count) {
    if (!pool) return;
    pthread_mutex_lock(&pool->lock);
    if (total_allocated) *total_allocated = pool->total_allocated;
    if (active_count) *active_count = pool->active_count;
    pthread_mutex_unlock(&pool->lock);
}
