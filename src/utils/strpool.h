#ifndef UTILS_STRPOOL_H
#define UTILS_STRPOOL_H

#include <stddef.h>

// Define maximum length for pooled strings (including null terminator)
// 64 bytes is a good size for role names ("User", "AI"), short status, tool names, etc.
#define STRPOOL_MAX_LEN 64

/**
 * @brief Initialize the global string pool.
 * This should be called once at startup.
 * 
 * @param capacity Initial number of strings to allocate.
 * @return 0 on success, -1 on failure.
 */
int strpool_init(size_t capacity);

/**
 * @brief Allocate a string from the pool if it fits.
 * If the string is longer than STRPOOL_MAX_LEN, it falls back to strdup().
 * 
 * @param s The string to duplicate.
 * @return Pointer to the allocated string (from pool or heap).
 */
char* strpool_alloc(const char* s);

/**
 * @brief Free a string.
 * Automatically detects if the string belongs to the pool or the heap.
 * 
 * @param s The string to free.
 */
void strpool_free(char* s);

/**
 * @brief Destroy the string pool and free all resources.
 * Warning: Ensure all pooled strings are no longer in use!
 */
void strpool_destroy(void);

/**
 * @brief Get pool statistics.
 * 
 * @param total_allocated Output for total allocated count.
 * @param active_count Output for currently active count.
 * @param heap_allocs Output for number of fallbacks to heap (strings > 64 bytes).
 */
void strpool_stats(size_t* total_allocated, size_t* active_count, size_t* heap_allocs);

#endif // UTILS_STRPOOL_H
