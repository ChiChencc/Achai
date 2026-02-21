#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <time.h>
#include "core/scheduler.h"
#include "utils/cJSON.h"
#include "utils/logger.h"
#include "tools/tool_wrapper.h"

// 解析时间字符串 (e.g., "1h30m", "90s", "10")
// 返回总秒数，失败返回 -1
static int parse_duration_str(const char* str) {
    if (!str || !*str) return -1;

    int total_seconds = 0;
    int current_num = 0;
    // int has_digit = 0; // Unused

    // 如果全是数字，默认按秒处理
    int all_digits = 1;
    for (const char* p = str; *p; p++) {
        if (!isdigit(*p)) {
            all_digits = 0;
            break;
        }
    }
    if (all_digits) {
        return atoi(str);
    }

    while (*str) {
        if (isdigit(*str)) {
            current_num = current_num * 10 + (*str - '0');
            // has_digit = 1;
        } else {
            // 遇到非数字字符，判断单位
            // 忽略空格
            if (*str == ' ') {
                str++;
                continue;
            }

            switch (*str) {
                case 'h': // hour
                case 'H':
                    total_seconds += current_num * 3600;
                    break;
                case 'm': // minute
                case 'M':
                    total_seconds += current_num * 60;
                    break;
                case 's': // second
                case 'S':
                    total_seconds += current_num;
                    break;
                default:
                    // 遇到未知字符，如果不是结尾，可能出错，这里简单忽略
                    break;
            }
            current_num = 0; // 重置
        }
        str++;
    }
    
    return total_seconds > 0 ? total_seconds : -1;
}

// tool_timer: 设置定时任务 (倒计时)
// 参数格式: ["duration_str", "task_description"]
char* tool_timer(cJSON* args, void* user_data) {
    if (!args || !cJSON_IsArray(args) || cJSON_GetArraySize(args) < 2) {
        return cJSON_strdup("Error: Invalid arguments. Usage: [\"duration_str\", \"task_description\"]");
    }

    cJSON* duration_item = cJSON_GetArrayItem(args, 0);
    cJSON* desc_item = cJSON_GetArrayItem(args, 1);

    if (!cJSON_IsString(duration_item) || !cJSON_IsString(desc_item)) {
        return cJSON_strdup("Error: Arguments must be strings.");
    }

    const char* duration_str = duration_item->valuestring;
    int seconds = parse_duration_str(duration_str);
    
    if (seconds <= 0) {
        char err_buf[128];
        snprintf(err_buf, sizeof(err_buf), "Error: Invalid duration format '%s'. Use '1h30m', '90s', etc.", duration_str);
        return cJSON_strdup(err_buf);
    }

    const char* task_desc = desc_item->valuestring;
    scheduler_add_task(seconds, task_desc);

    char buffer[256];
    snprintf(buffer, sizeof(buffer), "Timer set for %d seconds (%s): '%s'", seconds, duration_str, task_desc);
    LOG_I("[Tool:Timer] %s", buffer);
    return cJSON_strdup(buffer);
}

// Helper: 解析 HH:MM:SS 到 struct tm
static int parse_time_str(const char* time_str, int* hour, int* min, int* sec) {
    if (sscanf(time_str, "%d:%d:%d", hour, min, sec) != 3) {
        if (sscanf(time_str, "%d:%d", hour, min) == 2) {
            *sec = 0;
            return 1;
        }
        return 0;
    }
    return 1;
}

// tool_alarm: 设置智能闹钟
// 参数: [{"mode": "...", ...}, "task"]
char* tool_alarm(cJSON* args, void* user_data) {
    if (!args || !cJSON_IsArray(args) || cJSON_GetArraySize(args) < 2) {
        return cJSON_strdup("Error: Invalid arguments.");
    }

    cJSON* spec = cJSON_GetArrayItem(args, 0);
    cJSON* task_item = cJSON_GetArrayItem(args, 1);

    if (!cJSON_IsObject(spec) || !cJSON_IsString(task_item)) {
        return cJSON_strdup("Error: First arg must be JSON object, second arg must be string.");
    }

    const char* task_desc = task_item->valuestring;
    cJSON* mode_item = cJSON_GetObjectItem(spec, "mode");
    cJSON* time_item = cJSON_GetObjectItem(spec, "time");

    if (!mode_item || !cJSON_IsString(mode_item) || !time_item || !cJSON_IsString(time_item)) {
        return cJSON_strdup("Error: Missing 'mode' or 'time' field in spec.");
    }

    const char* mode = mode_item->valuestring;
    const char* time_str = time_item->valuestring;

    // 获取当前时间
    time_t now = time(NULL);
    struct tm tm_target = *localtime(&now);
    
    // 解析目标时间 HH:MM:SS
    int target_h, target_m, target_s;
    if (!parse_time_str(time_str, &target_h, &target_m, &target_s)) {
        return cJSON_strdup("Error: Invalid time format. Use HH:MM:SS");
    }
    tm_target.tm_hour = target_h;
    tm_target.tm_min = target_m;
    tm_target.tm_sec = target_s;

    if (strcmp(mode, "relative") == 0) {
        cJSON* offset = cJSON_GetObjectItem(spec, "offset");
        if (offset) {
            cJSON* y = cJSON_GetObjectItem(offset, "year");
            cJSON* m = cJSON_GetObjectItem(offset, "month");
            cJSON* d = cJSON_GetObjectItem(offset, "day");
            
            if (y) tm_target.tm_year += y->valueint;
            if (m) tm_target.tm_mon += m->valueint;
            if (d) tm_target.tm_mday += d->valueint;
        }
    } else if (strcmp(mode, "weekday") == 0) {
        cJSON* w_offset = cJSON_GetObjectItem(spec, "week_offset");
        cJSON* t_wday = cJSON_GetObjectItem(spec, "target_weekday"); // 1=Mon...7=Sun
        
        if (w_offset && t_wday) {
            int current_wday = tm_target.tm_wday; // 0=Sun, 1=Mon...
            if (current_wday == 0) current_wday = 7; // Convert 0(Sun) to 7 for easier calc
            
            int target_wd = t_wday->valueint;
            int week_off = w_offset->valueint;

            int days_diff = (target_wd - current_wday);
            if (days_diff < 0) days_diff += 7; // 如果目标是本周已过的日子，逻辑上通常指下周，但这里依靠 offset 控制
            
            // 如果 days_diff + offset 导致还是过去，通常 offset 应该足够大。
            // 这里简单处理： days_diff 是本周内的差距。
            // 加上 week_offset * 7
            
            tm_target.tm_mday += days_diff + (week_off * 7);
        }
    } else if (strcmp(mode, "absolute") == 0) {
        cJSON* y = cJSON_GetObjectItem(spec, "year");
        cJSON* m = cJSON_GetObjectItem(spec, "month");
        cJSON* d = cJSON_GetObjectItem(spec, "day");
        
        if (y) tm_target.tm_year = y->valueint - 1900;
        if (m) tm_target.tm_mon = m->valueint - 1;
        if (d) tm_target.tm_mday = d->valueint;
    } else {
        return cJSON_strdup("Error: Unknown mode.");
    }

    // 计算最终时间戳
    // mktime 会自动处理 overflow (e.g. 1月32日 -> 2月1日)
    time_t target_ts = mktime(&tm_target);
    
    if (target_ts == -1) {
        return cJSON_strdup("Error: Failed to calculate target time.");
    }

    double diff = difftime(target_ts, now);
    
    // 如果算出来是过去的时间，且是 relative 模式下的 0 天偏移（比如“今天下午2点”但现在是3点）
    // 通常应该视为明天？不，严格按参数来。如果用户说“今天下午2点”，LLM给的是 +0d，那就是过去。
    // 为了防止立即触发，我们可以提示错误或直接触发。
    // 这里我们允许设置过去的时间，Scheduler 会立即触发。

    if (diff < 0) {
        return cJSON_strdup("Warning: Target time is in the past. Alarm will trigger immediately.");
    }

    scheduler_add_task((int)diff, task_desc);

    char buffer[512];
    char time_buf[64];
    strftime(time_buf, sizeof(time_buf), "%Y-%m-%d %H:%M:%S", &tm_target);
    snprintf(buffer, sizeof(buffer), "Alarm set for %s (in %.0f seconds): '%s'", time_buf, diff, task_desc);
    
    LOG_I("[Tool:Alarm] %s", buffer);
    return cJSON_strdup(buffer);
}
