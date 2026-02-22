#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <errno.h>
#include <unistd.h>
#include "bootstrap.h"
#include "logger.h"

// 默认配置
#define DEFAULT_WORKSPACE_DIR "workspace"
#define DEFAULT_SKILLS_DIR "skills"
#define DEFAULT_LOGS_DIR "logs"
#define DEFAULT_MEMORY_DIR "memory"
#define DEFAULT_CONFIG_DIR "config"
#define DEFAULT_MCP_CONFIG_FILE "mcp_config.json"
#define DEFAULT_IOT_CONFIG_FILE "iot_config.json"
#define DEFAULT_IOT_DIR "IoT"

// 递归创建目录 (类似于 mkdir -p)
static int mkdir_p(const char *path) {
    char tmp[1024];
    char *p = NULL;
    size_t len;

    snprintf(tmp, sizeof(tmp), "%s", path);
    len = strlen(tmp);

    // 去除末尾斜杠
    if (tmp[len - 1] == '/')
        tmp[len - 1] = 0;

    for (p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = 0;
            if (mkdir(tmp, 0755) != 0) {
                if (errno != EEXIST) return -1;
            }
            *p = '/';
        }
    }
    
    if (mkdir(tmp, 0755) != 0) {
        if (errno != EEXIST) return -1;
    }
    
    return 0;
}

static int ensure_directory(const char* env_key, const char* default_val, const char* description) {
    const char* path = getenv(env_key);
    
    // 如果环境变量未设置，设置默认值
    if (!path) {
        // 获取当前工作目录
        char cwd[1024];
        if (getcwd(cwd, sizeof(cwd)) != NULL) {
            char full_path[2048];
            snprintf(full_path, sizeof(full_path), "%s/%s", cwd, default_val);
            
            setenv(env_key, full_path, 1);
            path = getenv(env_key); // Re-fetch
            
            // LOG_I("[Bootstrap] Set default %s: %s", description, path);
        } else {
            fprintf(stderr, "[Bootstrap] Error: Failed to get current working directory.\n");
            return -1;
        }
    }

    // 检查目录是否存在
    struct stat st = {0};
    if (stat(path, &st) == -1) {
        // 不存在，尝试创建
        if (mkdir_p(path) == 0) {
            printf("[Bootstrap] Created %s directory: %s\n", description, path);
        } else {
            fprintf(stderr, "[Bootstrap] Error: Failed to create %s directory '%s': %s\n", 
                    description, path, strerror(errno));
            return -1;
        }
    } else {
        // 存在，检查是否是目录
        if (!S_ISDIR(st.st_mode)) {
            fprintf(stderr, "[Bootstrap] Error: '%s' exists but is not a directory.\n", path);
            return -1;
        }
    }

    return 0;
}

// 专门处理 MCP Config
static int ensure_mcp_config() {
    const char* env_key = "ACHAI_MCP_CONFIG";
    const char* path = getenv(env_key);
    
    char config_dir[2048];
    char config_file[2048];
    
    if (!path) {
        char cwd[1024];
        if (getcwd(cwd, sizeof(cwd)) != NULL) {
            // Default to config/mcp_config.json
            snprintf(config_dir, sizeof(config_dir), "%s/%s", cwd, DEFAULT_CONFIG_DIR);
            snprintf(config_file, sizeof(config_file), "%s/%s", config_dir, DEFAULT_MCP_CONFIG_FILE);
            
            setenv(env_key, config_file, 1);
            path = getenv(env_key);
        } else {
            return -1;
        }
    } else {
        // Parse dir from existing path
        strncpy(config_file, path, sizeof(config_file));
        char* last_slash = strrchr(config_file, '/');
        if (last_slash) {
            *last_slash = 0;
            strncpy(config_dir, config_file, sizeof(config_dir));
            // Restore
            strncpy(config_file, path, sizeof(config_file));
        } else {
            // No slash, file in current dir
            char cwd[1024];
            getcwd(cwd, sizeof(cwd));
            snprintf(config_dir, sizeof(config_dir), "%s", cwd);
        }
    }
    
    // Ensure directory exists
    struct stat st = {0};
    if (stat(config_dir, &st) == -1) {
        if (mkdir_p(config_dir) == 0) {
            printf("[Bootstrap] Created Config directory: %s\n", config_dir);
        } else {
            fprintf(stderr, "[Bootstrap] Error creating config dir: %s\n", strerror(errno));
            return -1;
        }
    }
    
    // Ensure file exists (create default if not)
    if (stat(config_file, &st) == -1) {
        FILE* f = fopen(config_file, "w");
        if (f) {
            fprintf(f, "{\n  \"mcpServers\": {}\n}\n");
            fclose(f);
            printf("[Bootstrap] Created default MCP config: %s\n", config_file);
        } else {
            fprintf(stderr, "[Bootstrap] Error creating config file: %s\n", strerror(errno));
            return -1;
        }
    }
    
    return 0;
}

// 专门处理 IoT Config
static int ensure_iot_config() {
    const char* env_key = "ACHAI_IOT_CONFIG";
    const char* path = getenv(env_key);
    
    char config_dir[2048];
    char config_file[2048];
    
    if (!path) {
        char cwd[1024];
        if (getcwd(cwd, sizeof(cwd)) != NULL) {
            // Default to config/iot_config.json
            snprintf(config_dir, sizeof(config_dir), "%s/%s", cwd, DEFAULT_CONFIG_DIR);
            snprintf(config_file, sizeof(config_file), "%s/%s", config_dir, DEFAULT_IOT_CONFIG_FILE);
            
            setenv(env_key, config_file, 1);
            path = getenv(env_key);
        } else {
            return -1;
        }
    } else {
        // Parse dir from existing path
        strncpy(config_file, path, sizeof(config_file));
        char* last_slash = strrchr(config_file, '/');
        if (last_slash) {
            *last_slash = 0;
            strncpy(config_dir, config_file, sizeof(config_dir));
            // Restore
            strncpy(config_file, path, sizeof(config_file));
        } else {
            // No slash, file in current dir
            char cwd[1024];
            getcwd(cwd, sizeof(cwd));
            snprintf(config_dir, sizeof(config_dir), "%s", cwd);
        }
    }
    
    // Ensure directory exists
    struct stat st = {0};
    if (stat(config_dir, &st) == -1) {
        if (mkdir_p(config_dir) == 0) {
            printf("[Bootstrap] Created Config directory: %s\n", config_dir);
        } else {
            fprintf(stderr, "[Bootstrap] Error creating config dir: %s\n", strerror(errno));
            return -1;
        }
    }
    
    // Ensure file exists (create default if not)
    if (stat(config_file, &st) == -1) {
        FILE* f = fopen(config_file, "w");
        if (f) {
            // Write default IoT config
            fprintf(f, "{\n  \"devices\": []\n}\n");
            fclose(f);
            printf("[Bootstrap] Created default IoT config: %s\n", config_file);
        } else {
            fprintf(stderr, "[Bootstrap] Error creating config file: %s\n", strerror(errno));
            return -1;
        }
    }
    
    return 0;
}

int bootstrap_init(void) {
    int ret = 0;
    
    // 1. Workspace
    if (ensure_directory("ACHAI_WORKSPACE", DEFAULT_WORKSPACE_DIR, "Workspace") != 0) {
        ret = -1;
    }

    // 2. Skills Directory
    if (ensure_directory("ACHAI_SKILLS_DIR", DEFAULT_SKILLS_DIR, "Skills") != 0) {
        ret = -1;
    }

    // 3. Logs Directory
    if (ensure_directory("ACHAI_LOGS_DIR", DEFAULT_LOGS_DIR, "Logs") != 0) {
        ret = -1;
    }
    
    // 4. Memory Directory
    if (ensure_directory("ACHAI_MEMORY_PATH", DEFAULT_MEMORY_DIR, "Memory") != 0) {
        ret = -1;
    }
    
    // 5. MCP Config
    if (ensure_mcp_config() != 0) {
        ret = -1;
    }

    // 6. IoT Config
    if (ensure_iot_config() != 0) {
        ret = -1;
    }

    // 7. IoT Directory
    if (ensure_directory("ACHAI_IOT_DIR", DEFAULT_IOT_DIR, "IoT") != 0) {
        ret = -1;
    }

    return ret;
}
