#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "tools.h"
#include "utils/logger.h"

static char* resolve_path(const char* path) {
    if (!path) return NULL;
    
    // If absolute path, use as is
    if (path[0] == '/') {
        return cJSON_strdup(path);
    }
    
    // If relative, prepend ACHAI_WORKSPACE
    const char* workspace = getenv("ACHAI_WORKSPACE");
    if (!workspace) {
        return cJSON_strdup(path);
    }
    
    size_t len = strlen(workspace) + 1 + strlen(path) + 1;
    char* full_path = cJSON_malloc(len);
    if (!full_path) return NULL;
    
    snprintf(full_path, len, "%s/%s", workspace, path);
    return full_path;
}

DEFINE_TOOL(write_file) {
    GET_ARG_STR(0, path);
    GET_ARG_STR(1, content);
    
    char* full_path = resolve_path(path);
    if (!full_path) {
        RETURN_ERROR("Failed to resolve path.");
    }
    
    LOG_I("Writing file: %s (%lu bytes)", full_path, strlen(content));
    
    FILE* fp = fopen(full_path, "w");
    if (!fp) {
        char err_msg[256];
        snprintf(err_msg, sizeof(err_msg), "Failed to open file for writing: %s", full_path);
        cJSON_free(full_path);
        RETURN_ERROR(err_msg);
    }
    
    if (fputs(content, fp) == EOF) {
        fclose(fp);
        cJSON_free(full_path);
        RETURN_ERROR("Failed to write content to file.");
    }
    
    fclose(fp);
    cJSON_free(full_path);
    
    RETURN_STRING("Success");
}
