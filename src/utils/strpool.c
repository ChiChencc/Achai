#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <pthread.h>
#include "strpool.h"
#include "logger.h"

// Define the chunk structure
typedef struct StrChunk {
    char* memory;           // Pointer to the large block of memory
    size_t capacity;        // Number of strings in this chunk
    struct StrChunk* next;  // Next chunk in the list
} StrChunk;

// Define the node structure for the free list
typedef struct StrNode {
    struct StrNode* next;
} StrNode;

// Global pool state
static struct {
    StrNode* free_list;     // Head of the free list
    StrChunk* chunks;       // List of allocated chunks
    size_t chunk_capacity;  // Default capacity for new chunks
    size_t total_allocated; // Total strings allocated (pooled)
    size_t active_count;    // Currently active strings (pooled)
    size_t heap_allocs;     // Number of strings allocated on heap (> STRPOOL_MAX_LEN)
    pthread_mutex_t lock;   // Thread safety
    int initialized;        // Initialization flag
} g_strpool = {0};

// Helper to align size (though for char[64] alignment is usually fine, 
// let's ensure 8-byte alignment for safety on all archs)
#define STRPOOL_ALIGNMENT 8
static size_t align_up(size_t size) {
    return (size + STRPOOL_ALIGNMENT - 1) & ~(STRPOOL_ALIGNMENT - 1);
}

// The actual size of each block including overhead if any.
// Here we just use the max string length.
// We need to ensure sizeof(StrNode) <= STRPOOL_MAX_LEN, which is true (8 <= 64).
#define BLOCK_SIZE STRPOOL_MAX_LEN

int strpool_init(size_t capacity) {
    if (g_strpool.initialized) return 0;
    
    if (pthread_mutex_init(&g_strpool.lock, NULL) != 0) {
        LOG_E("Failed to initialize strpool mutex");
        return -1;
    }
    
    g_strpool.chunk_capacity = (capacity > 0) ? capacity : 1024;
    g_strpool.free_list = NULL;
    g_strpool.chunks = NULL;
    g_strpool.total_allocated = 0;
    g_strpool.active_count = 0;
    g_strpool.heap_allocs = 0;
    g_strpool.initialized = 1;
    
    LOG_I("String pool initialized with capacity %zu (max len: %d)", g_strpool.chunk_capacity, STRPOOL_MAX_LEN);
    return 0;
}

static int expand_pool(void) {
    size_t size_bytes = g_strpool.chunk_capacity * BLOCK_SIZE;
    void* memory = malloc(size_bytes);
    if (!memory) {
        LOG_E("Failed to allocate chunk for strpool");
        return -1;
    }

    StrChunk* chunk = (StrChunk*)malloc(sizeof(StrChunk));
    if (!chunk) {
        free(memory);
        LOG_E("Failed to allocate chunk tracker for strpool");
        return -1;
    }
    
    chunk->memory = (char*)memory;
    chunk->capacity = g_strpool.chunk_capacity;
    chunk->next = g_strpool.chunks;
    g_strpool.chunks = chunk;

    // Link the new blocks
    char* ptr = (char*)memory;
    for (size_t i = 0; i < g_strpool.chunk_capacity - 1; i++) {
        StrNode* node = (StrNode*)(ptr + i * BLOCK_SIZE);
        node->next = (StrNode*)(ptr + (i + 1) * BLOCK_SIZE);
    }

    // Last node points to the old free list
    StrNode* last_node = (StrNode*)(ptr + (g_strpool.chunk_capacity - 1) * BLOCK_SIZE);
    last_node->next = g_strpool.free_list;

    // Update free list head
    g_strpool.free_list = (StrNode*)memory;
    
    g_strpool.total_allocated += g_strpool.chunk_capacity;
    
    LOG_D("String pool expanded: +%zu blocks", g_strpool.chunk_capacity);
    return 0;
}

// Check if a pointer belongs to one of our chunks
static int is_pooled_ptr(void* ptr) {
    StrChunk* chunk = g_strpool.chunks;
    while (chunk) {
        char* start = chunk->memory;
        char* end = start + (chunk->capacity * BLOCK_SIZE);
        if ((char*)ptr >= start && (char*)ptr < end) {
            return 1;
        }
        chunk = chunk->next;
    }
    return 0;
}

char* strpool_alloc(const char* s) {
    if (!s) return NULL;
    
    size_t len = strlen(s);
    
    // If too long, use heap
    if (len >= STRPOOL_MAX_LEN) {
        pthread_mutex_lock(&g_strpool.lock);
        g_strpool.heap_allocs++;
        pthread_mutex_unlock(&g_strpool.lock);
        return strdup(s);
    }
    
    if (!g_strpool.initialized) {
        strpool_init(1024);
    }

    pthread_mutex_lock(&g_strpool.lock);

    if (!g_strpool.free_list) {
        if (expand_pool() != 0) {
            pthread_mutex_unlock(&g_strpool.lock);
            return strdup(s); // Fallback to heap on expansion failure
        }
    }

    StrNode* node = g_strpool.free_list;
    g_strpool.free_list = node->next;
    g_strpool.active_count++;

    pthread_mutex_unlock(&g_strpool.lock);
    
    char* dest = (char*)node;
    strcpy(dest, s);
    return dest;
}

void strpool_free(char* s) {
    if (!s) return;
    
    if (!g_strpool.initialized) {
        free(s);
        return;
    }

    pthread_mutex_lock(&g_strpool.lock);
    
    // Check if it's in our pool
    if (is_pooled_ptr(s)) {
        StrNode* node = (StrNode*)s;
        node->next = g_strpool.free_list;
        g_strpool.free_list = node;
        g_strpool.active_count--;
        pthread_mutex_unlock(&g_strpool.lock);
    } else {
        pthread_mutex_unlock(&g_strpool.lock);
        // It's a heap string
        free(s);
    }
}

void strpool_destroy(void) {
    if (!g_strpool.initialized) return;

    pthread_mutex_lock(&g_strpool.lock);

    StrChunk* chunk = g_strpool.chunks;
    while (chunk) {
        StrChunk* next = chunk->next;
        free(chunk->memory);
        free(chunk);
        chunk = next;
    }
    
    g_strpool.chunks = NULL;
    g_strpool.free_list = NULL;
    g_strpool.total_allocated = 0;
    g_strpool.active_count = 0;
    g_strpool.initialized = 0;

    pthread_mutex_unlock(&g_strpool.lock);
    pthread_mutex_destroy(&g_strpool.lock);
}

void strpool_stats(size_t* total_allocated, size_t* active_count, size_t* heap_allocs) {
    if (!g_strpool.initialized) return;
    
    pthread_mutex_lock(&g_strpool.lock);
    if (total_allocated) *total_allocated = g_strpool.total_allocated;
    if (active_count) *active_count = g_strpool.active_count;
    if (heap_allocs) *heap_allocs = g_strpool.heap_allocs;
    pthread_mutex_unlock(&g_strpool.lock);
}
