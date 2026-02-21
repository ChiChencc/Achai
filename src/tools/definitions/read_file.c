#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#include "tools.h"
#include "utils/logger.h"

#define MAX_FILE_SIZE (1024 * 1024) // 1MB limit

static char* resolve_path(const char* path) {
    if (!path) return NULL;
    
    // If absolute path, use as is
    if (path[0] == '/') {
        return cJSON_strdup(path);
    }
    
    // If relative, prepend ACHAI_WORKSPACE
    const char* workspace = getenv("ACHAI_WORKSPACE");
    if (!workspace) {
        // Fallback to current directory if no workspace defined
        return cJSON_strdup(path);
    }
    
    size_t len = strlen(workspace) + 1 + strlen(path) + 1;
    char* full_path = (char*)cJSON_malloc(len);
    if (!full_path) return NULL;
    
    snprintf(full_path, len, "%s/%s", workspace, path);
    return full_path;
}

DEFINE_TOOL(read_file) {
    GET_ARG_STR(0, path);
    
    char* full_path = resolve_path(path);
    if (!full_path) {
        RETURN_ERROR("Failed to resolve path.");
    }
    
    LOG_I("Reading file: %s", full_path);
    
    FILE* fp = fopen(full_path, "r");
    if (!fp) {
        char err_msg[256];
        snprintf(err_msg, sizeof(err_msg), "Failed to open file: %s", full_path);
        cJSON_free(full_path);
        RETURN_ERROR(err_msg);
    }
    
    // Get file size
    fseek(fp, 0, SEEK_END);
    long fsize = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    
    if (fsize < 0) {
        fclose(fp);
        cJSON_free(full_path);
        RETURN_ERROR("Failed to get file size.");
    }
    
    if (fsize > MAX_FILE_SIZE) {
        fclose(fp);
        cJSON_free(full_path);
        RETURN_ERROR("File too large (limit 1MB).");
    }
    
    char* content = (char*)cJSON_malloc(fsize + 1);
    if (!content) {
        fclose(fp);
        cJSON_free(full_path);
        RETURN_ERROR("Memory allocation failed.");
    }
    
    size_t read_size = fread(content, 1, fsize, fp);
    if (read_size != (size_t)fsize) {
        // It's possible for ftell to report more bytes than fread (e.g. CRLF vs LF on Windows, but this is Linux)
        // Or partial read error. We'll just null terminate what we got.
        if (ferror(fp)) {
            cJSON_free(content);
            fclose(fp);
            cJSON_free(full_path);
            RETURN_ERROR("Error reading file.");
        }
    }
    content[read_size] = '\0';
    
    fclose(fp);
    cJSON_free(full_path);
    
    return content;
}
