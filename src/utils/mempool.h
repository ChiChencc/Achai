#ifndef UTILS_MEMPOOL_H
#define UTILS_MEMPOOL_H

#include <stddef.h>
#include <pthread.h>

typedef struct MemChunk {
    void* memory;
    struct MemChunk* next;
} MemChunk;

typedef struct MemNode {
    struct MemNode* next;
} MemNode;

typedef struct {
    size_t block_size;      // Size of each object
    size_t chunk_capacity;  // Number of objects per chunk
    MemNode* free_list;     // Head of free list
    MemChunk* chunks;       // List of allocated chunks (for cleanup)
    pthread_mutex_t lock;   // Thread safety
    size_t total_allocated; // Stats: Total objects allocated
    size_t active_count;    // Stats: Currently active objects
} MemPool;

/**
 * @brief Initialize a memory pool.
 * 
 * @param pool Pointer to the pool structure.
 * @param block_size Size of each object (e.g., sizeof(MyStruct)).
 * @param chunk_capacity Number of objects to allocate at once when pool is empty.
 * @return 0 on success, -1 on failure.
 */
int mempool_init(MemPool* pool, size_t block_size, size_t chunk_capacity);

/**
 * @brief Allocate an object from the pool.
 * 
 * @param pool Pointer to the pool structure.
 * @return Pointer to the allocated memory, or NULL on failure.
 */
void* mempool_alloc(MemPool* pool);

/**
 * @brief Free an object back to the pool.
 * 
 * @param pool Pointer to the pool structure.
 * @param ptr Pointer to the object to free.
 */
void mempool_free(MemPool* pool, void* ptr);

/**
 * @brief Destroy the pool and free all allocated chunks.
 * Warning: Ensure all objects are no longer in use!
 * 
 * @param pool Pointer to the pool structure.
 */
void mempool_destroy(MemPool* pool);

/**
 * @brief Get pool statistics.
 * 
 * @param pool Pointer to the pool structure.
 * @param total_allocated Output for total allocated count.
 * @param active_count Output for currently active count.
 */
void mempool_stats(MemPool* pool, size_t* total_allocated, size_t* active_count);

#endif // UTILS_MEMPOOL_H
