#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <stdarg.h>
#include "logger.h"
#include "cJSON.h"

int g_log_level = LOG_LEVEL_USER;

void logger_init(void) {
    // 1. Try Environment Variable first
    const char* debug_env = getenv("ACHAI_LOGGER");
    if (debug_env) {
        g_log_level = atoi(debug_env);
        printf("[Logger] Log level set to %d (ENV).\n", g_log_level);
        return;
    }

    // 2. Try .env file
    FILE* fp = fopen(".env", "r");
    if (fp) {
        char line[256];
        while (fgets(line, sizeof(line), fp)) {
            line[strcspn(line, "\n")] = 0;
            if (strncmp(line, "ACHAI_LOGGER=", 13) == 0) {
                 g_log_level = atoi(line + 13);
                 printf("[Logger] Log level set to %d (.env).\n", g_log_level);
                 break;
            }
        }
        fclose(fp);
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
    fprintf(out_stream, "[%s] [%s] [%s:%d] ", time_buf, level_str, file, line);

    // Print User Message
    va_list args;
    va_start(args, fmt);
    vfprintf(out_stream, fmt, args);
    va_end(args);

    // Newline
    fprintf(out_stream, "\n");
}

void logger_log_json(int level, const char* file, int line, const char* title, const char* json_str) {
    char time_buf[20];
    FILE* out_stream;
    const char* level_str;
    get_log_meta(level, time_buf, sizeof(time_buf), &out_stream, &level_str);

    // Parse JSON
    cJSON* json = cJSON_Parse(json_str);
    char* pretty_json = NULL;
    if (json) {
        pretty_json = cJSON_Print(json); // Pretty print
        cJSON_Delete(json);
    } else {
        pretty_json = strdup(json_str ? json_str : "(null)"); // Fallback
    }

    // Print Header
    fprintf(out_stream, "[%s] [%s] [%s:%d] %s:\n%s\n", 
            time_buf, level_str, file, line, title, pretty_json);

    if (pretty_json) free(pretty_json);
}

