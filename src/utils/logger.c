#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <stdarg.h>
#include <stdbool.h>
#include "logger.h"
#include "cJSON.h"

int g_log_level = LOG_LEVEL_USER;
static FILE* g_log_fp = NULL;
static int g_log_to_console = 1;

void logger_init(void) {
    // 1. Try Environment Variable first
    const char* debug_env = getenv("ACHAI_LOGGER");
    if (debug_env) {
        g_log_level = atoi(debug_env);
    }
    
    const char* console_env = getenv("ACHAI_LOG_TO_CONSOLE");
    if (console_env) {
        g_log_to_console = atoi(console_env);
    }
    
    // 2. Open log file
    time_t now;
    time(&now);
    struct tm* tm_info = localtime(&now);
    char filename[512];
    
    // 从环境变量获取日志目录，默认为 "logs"
    const char* log_dir = getenv("ACHAI_LOGS_DIR");
    if (!log_dir) log_dir = "logs";
    
    // 构造完整路径: log_dir/achai_YYYYMMDD_HHMMSS.log
    snprintf(filename, sizeof(filename), "%s/achai_%04d%02d%02d_%02d%02d%02d.log", 
             log_dir,
             tm_info->tm_year + 1900, tm_info->tm_mon + 1, tm_info->tm_mday,
             tm_info->tm_hour, tm_info->tm_min, tm_info->tm_sec);
    
    g_log_fp = fopen(filename, "a");
    if (g_log_fp) {
        if (g_log_to_console) {
            printf("[Logger] Logging to file: %s\n", filename);
        }
    } else {
        if (g_log_to_console) {
            perror("[Logger] Failed to open log file");
        }
    }
}

void logger_set_level(int level) {
    g_log_level = level;
}

void logger_cleanup(void) {
    if (g_log_fp) {
        fclose(g_log_fp);
        g_log_fp = NULL;
    }
}

static void get_log_meta(int level, char* time_buf, size_t time_size, FILE** out_stream, const char** level_str) {
    time_t now;
    time(&now);
    struct tm* tm_info = localtime(&now);
    strftime(time_buf, time_size, "%H:%M:%S", tm_info);

    *out_stream = stdout;
    *level_str = "INFO"; // Default

    switch (level) {
        case LOG_LEVEL_ERROR:
            *level_str = "ERROR";
            *out_stream = stderr;
            break;
        case LOG_LEVEL_USER:
            *level_str = "USER";
            break;
        case LOG_LEVEL_PROCESS:
            *level_str = "PROC";
            break;
        case LOG_LEVEL_DEBUG:
            *level_str = "DEBUG";
            break;
    }
}

void logger_log(int level, const char* file, int line, const char* fmt, ...) {
    char time_buf[20];
    FILE* out_stream;
    const char* level_str;
    get_log_meta(level, time_buf, sizeof(time_buf), &out_stream, &level_str);

    // Print Header: [Time] [Level] [File:Line]
    if (g_log_to_console) {
        fprintf(out_stream, "[%s] [%s] [%s:%d] ", time_buf, level_str, file, line);
    }
    if (g_log_fp) {
        fprintf(g_log_fp, "[%s] [%s] [%s:%d] ", time_buf, level_str, file, line);
    }

    // Print User Message
    va_list args;
    
    if (g_log_to_console) {
        va_start(args, fmt);
        vfprintf(out_stream, fmt, args);
        va_end(args);
    }
    
    if (g_log_fp) {
        va_start(args, fmt);
        vfprintf(g_log_fp, fmt, args);
        va_end(args);
    }

    // Newline
    if (g_log_to_console) fprintf(out_stream, "\n");
    if (g_log_fp) {
        fprintf(g_log_fp, "\n");
        fflush(g_log_fp); // Ensure written immediately
    }
}

void logger_log_json(int level, const char* file, int line, const char* title, const char* json_str) {
    char time_buf[20];
    FILE* out_stream;
    const char* level_str;
    get_log_meta(level, time_buf, sizeof(time_buf), &out_stream, &level_str);

    // Parse JSON
    cJSON* json = cJSON_Parse(json_str);
    char* pretty_json = NULL;
    bool is_cjson_alloc = false;

    if (json) {
        pretty_json = cJSON_Print(json); // Pretty print
        cJSON_Delete(json);
        is_cjson_alloc = true;
    } else {
        pretty_json = strdup(json_str ? json_str : "(null)"); // Fallback
        is_cjson_alloc = false;
    }

    // Print Header
    if (g_log_to_console) {
        fprintf(out_stream, "[%s] [%s] [%s:%d] %s:\n%s\n", 
            time_buf, level_str, file, line, title, pretty_json);
    }
    
    if (g_log_fp) {
        fprintf(g_log_fp, "[%s] [%s] [%s:%d] %s:\n%s\n", 
            time_buf, level_str, file, line, title, pretty_json);
        fflush(g_log_fp);
    }

    if (pretty_json) {
        if (is_cjson_alloc) cJSON_free(pretty_json);
        else free(pretty_json);
    }
}

