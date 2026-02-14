#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include "../../core/scheduler.h"
#include "../../utils/cJSON.h"
#include "../../utils/logger.h"

// tool_timer: 设置定时任务
// 参数格式: ["seconds", "task_description"]
// 例如: ["10", "Remind me to drink water"]
char* tool_timer(cJSON* args) {
    if (!args || !cJSON_IsArray(args) || cJSON_GetArraySize(args) < 2) {
        return strdup("Error: Invalid arguments. Usage: [\"seconds\", \"task_description\"]");
    }

    cJSON* sec_item = cJSON_GetArrayItem(args, 0);
    cJSON* desc_item = cJSON_GetArrayItem(args, 1);

    if (!cJSON_IsString(sec_item) || !cJSON_IsString(desc_item)) {
        return strdup("Error: Arguments must be strings.");
    }

    int seconds = atoi(sec_item->valuestring);
    if (seconds <= 0) {
        return strdup("Error: Seconds must be a positive integer.");
    }

    const char* task_desc = desc_item->valuestring;

    // 添加到调度器
    // 注意：scheduler_add_task 内部会复制 task_desc，所以这里不需要 strdup
    scheduler_add_task(seconds, task_desc);

    char buffer[256];
    snprintf(buffer, sizeof(buffer), "Timer set for %d seconds: '%s'", seconds, task_desc);
    
    LOG_I("[Tool:Timer] %s", buffer);

    return strdup(buffer);
}
