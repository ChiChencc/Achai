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
#define DEFAULT_DATA_DIR "data" // 后续可能用到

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

    // 4. Data Directory (Optional, for future use like sqlite db)
    // if (ensure_directory("ACHAI_DATA_DIR", DEFAULT_DATA_DIR, "Data") != 0) {
    //     ret = -1;
    // }

    return ret;
}
