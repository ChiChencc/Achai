#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "env_loader.h"
#include "logger.h"

// 去除字符串两端的空白字符和换行符
static char* trim(char* str) {
    char* end;

    // Trim leading space
    while (*str == ' ' || *str == '\t' || *str == '\n' || *str == '\r') str++;

    if (*str == 0) return str;

    // Trim trailing space
    end = str + strlen(str) - 1;
    while (end > str && (*end == ' ' || *end == '\t' || *end == '\n' || *end == '\r')) end--;

    // Write new null terminator character
    *(end + 1) = 0;

    return str;
}

static int load_file(const char* filepath) {
    FILE* fp = fopen(filepath, "r");
    if (!fp) return -1;

    char line[1024];
    int count = 0;

    while (fgets(line, sizeof(line), fp)) {
        // Skip comments and empty lines
        char* trimmed_line = trim(line);
        if (trimmed_line[0] == '#' || trimmed_line[0] == '\0') continue;

        char* delimiter = strchr(trimmed_line, '=');
        if (delimiter) {
            *delimiter = '\0';
            char* key = trim(trimmed_line);
            char* value = trim(delimiter + 1);

            // 如果值被引号包围，去除引号
            size_t val_len = strlen(value);
            if (val_len >= 2 && 
                ((value[0] == '"' && value[val_len-1] == '"') || 
                 (value[0] == '\'' && value[val_len-1] == '\''))) {
                value[val_len-1] = '\0';
                value++;
            }

            // setenv(key, value, 0) -> 0 means do not overwrite existing env vars
            if (setenv(key, value, 0) == 0) {
                // printf("[EnvLoader] Loaded: %s=%s\n", key, value);
                count++;
            } else {
                // printf("[EnvLoader] Skipped (exists): %s\n", key);
            }
        }
    }

    fclose(fp);
    return count;
}

int load_dotenv(void) {
    int loaded = 0;

    // 1. Try current directory
    // We use setenv with overwrite=0, so the first loaded file has higher priority.
    if (load_file(".env") >= 0) {
        // LOG_I("Loaded .env from current directory.");
        loaded = 1;
    }

    // 2. Try parent directory (useful for build/ directory)
    // This allows cascading configuration: build/.env overrides ../.env
    if (load_file("../.env") >= 0) {
        // LOG_I("Loaded .env from parent directory.");
        loaded = 1;
    }

    // 3. Try ../../.env just in case
    if (load_file("../../.env") >= 0) {
        loaded = 1;
    }

    // Not found is not necessarily an error (maybe relying on system env)
    return loaded ? 0 : -1;
}
