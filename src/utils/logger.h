#ifndef UTILS_LOGGER_H
#define UTILS_LOGGER_H

#include <stdio.h>
#include <stdarg.h>

// Log Levels
// 0: USER (Minimal) - Only user messages, tool execution requests, and final answers
#define LOG_LEVEL_USER 0
// 1: PROCESS (Think/Act) - Includes Think, Act, Observe, and execution details
#define LOG_LEVEL_PROCESS 1
// 2: DEBUG (Full) - Includes full network requests/responses and debug info
#define LOG_LEVEL_DEBUG 2

// Error is always shown regardless of level
#define LOG_LEVEL_ERROR -1

// Current Log Level (Default: USER)
extern int g_log_level;

// Init function (checks ACHAI_DEBUG env var)
void logger_init(void);

// Set log level manually
void logger_set_level(int level);

// Cleanup function (close file)
void logger_cleanup(void);

// Core logging function
void logger_log(int level, const char* file, int line, const char* fmt, ...);

// JSON pretty print helper
void logger_log_json(int level, const char* file, int line, const char* title, const char* json_str);

// Macros for easy usage
#define LOG_E(...) logger_log(LOG_LEVEL_ERROR, __FILE__, __LINE__, __VA_ARGS__)

// Level 0: User info
#define LOG_U(...) \
    do { \
        if (g_log_level >= LOG_LEVEL_USER) { \
            logger_log(LOG_LEVEL_USER, __FILE__, __LINE__, __VA_ARGS__); \
        } \
    } while(0)

// Level 1: Process info
#define LOG_P(...) \
    do { \
        if (g_log_level >= LOG_LEVEL_PROCESS) { \
            logger_log(LOG_LEVEL_PROCESS, __FILE__, __LINE__, __VA_ARGS__); \
        } \
    } while(0)

// Level 2: Debug info
#define LOG_D(...) \
    do { \
        if (g_log_level >= LOG_LEVEL_DEBUG) { \
            logger_log(LOG_LEVEL_DEBUG, __FILE__, __LINE__, __VA_ARGS__); \
        } \
    } while(0)

// Warning macro
#define LOG_W(...) \
    do { \
        logger_log(LOG_LEVEL_USER, __FILE__, __LINE__, "[WARN] " __VA_ARGS__); \
    } while(0)

#define LOG_JSON_D(title, json_str) \
    do { \
        if (g_log_level >= LOG_LEVEL_DEBUG) { \
            logger_log_json(LOG_LEVEL_DEBUG, __FILE__, __LINE__, title, json_str); \
        } \
    } while(0)

// Legacy alias compatibility
#define LOG_I LOG_P 
#define LOG_INFO LOG_I
#define LOG_WARN LOG_W
#define LOG_ERROR LOG_E
#define LOG_DEBUG LOG_D

#endif // UTILS_LOGGER_H
