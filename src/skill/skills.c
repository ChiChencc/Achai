#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <sys/stat.h>
#include "skills.h"
#include "../utils/cJSON.h"
#include "../utils/logger.h"

#define MAX_PATH 1024
#define MAX_LINE 1024

    // Helper to parse Front Matter from SKILL.md
    // Returns 0 on success, -1 on failure
    static int parse_front_matter(const char* file_path, char** name, char** desc) {
        FILE* fp = fopen(file_path, "r");
        if (!fp) return -1;
    
        char line[MAX_LINE];
        
        // Check first line is ---
        if (!fgets(line, sizeof(line), fp) || strncmp(line, "---", 3) != 0) {
            fclose(fp);
            return -1;
        }
    
        *name = NULL;
        *desc = NULL;
    
        while (fgets(line, sizeof(line), fp)) {
            if (strncmp(line, "---", 3) == 0) break; // End of front matter
    
            // Remove newline
            line[strcspn(line, "\n")] = 0;
    
            char* colon = strchr(line, ':');
            if (colon) {
                *colon = '\0';
                char* key = line;
                char* val = colon + 1;
                
                // Trim whitespace
                while (*val == ' ') val++;
    
                if (strcmp(key, "name") == 0) {
                    *name = strdup(val);
                } else if (strcmp(key, "description") == 0) {
                    *desc = strdup(val);
                }
            }
        }
    
        fclose(fp);
    
        if (*name && *desc) return 0;
        
        if (*name) free(*name);
        if (*desc) free(*desc);
        return -1;
    }
    
    char* skills_get_json_list(const char* base_path) {
        DIR* dir = opendir(base_path);
        if (!dir) {
            LOG_E("Failed to open skills directory: %s", base_path);
            return NULL;
        }
    
        cJSON* skills_arr = cJSON_CreateArray();
        struct dirent* entry;
    
        while ((entry = readdir(dir)) != NULL) {
            if (entry->d_type == DT_DIR) {
                if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) continue;
    
                char skill_path[MAX_PATH];
                snprintf(skill_path, sizeof(skill_path), "%s/%s/SKILL.md", base_path, entry->d_name);
    
                // Check if SKILL.md exists
                struct stat st;
                if (stat(skill_path, &st) == 0) {
                    char* name = NULL;
                    char* desc = NULL;
                    
                    if (parse_front_matter(skill_path, &name, &desc) == 0) {
                        cJSON* skill_obj = cJSON_CreateObject();
                        
                        // Override parsed name with directory name to ensure it matches loading target
                        // The directory name is the canonical ID
                        if (name) free(name);
                        name = strdup(entry->d_name);
    
                        printf("[SKILL] %s\n", name);
                        
                        cJSON_AddStringToObject(skill_obj, "skill_name", name);
                        cJSON_AddStringToObject(skill_obj, "skill_desc", desc);
                        cJSON_AddItemToArray(skills_arr, skill_obj);
    
                        free(name);
                        free(desc);
                    }
                }
            }
        }
    
        closedir(dir);
    
        char* json_str = cJSON_PrintUnformatted(skills_arr);
        cJSON_Delete(skills_arr);
        return json_str;
    }

char* skills_load_content(const char* base_path, const char* skill_name) {
    char skill_path[MAX_PATH];
    snprintf(skill_path, sizeof(skill_path), "%s/%s/SKILL.md", base_path, skill_name);

    LOG_D("Attempting to load skill from: %s", skill_path);

    FILE* fp = fopen(skill_path, "r");
    if (!fp) {
        LOG_E("Failed to open skill file: %s", skill_path);
        return NULL;
    }

    // Read entire file
    fseek(fp, 0, SEEK_END);
    long fsize = ftell(fp);
    fseek(fp, 0, SEEK_SET);

    if (fsize < 0) {
        LOG_E("Failed to get file size for: %s", skill_path);
        fclose(fp);
        return NULL;
    }

    char* content = malloc(fsize + 1);
    if (!content) {
        LOG_E("Failed to allocate memory for skill content");
        fclose(fp);
        return NULL;
    }

    if (fread(content, 1, fsize, fp) != (size_t)fsize) {
        LOG_E("Failed to read skill content fully");
        free(content);
        fclose(fp);
        return NULL;
    }
    content[fsize] = 0;
    fclose(fp);

    LOG_D("Successfully loaded skill content (%ld bytes)", fsize);

    // Create JSON object
    cJSON* root = cJSON_CreateObject();
    cJSON_AddStringToObject(root, "skill_name", skill_name);
    cJSON_AddStringToObject(root, "skill_content", content);
    
    free(content);

    char* json_str = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    return json_str;
}
