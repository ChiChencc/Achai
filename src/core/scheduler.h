#ifndef SCHEDULER_H
#define SCHEDULER_H

#include <time.h>
#include <sys/time.h>
#include "../utils/cJSON.h"

// 任务结构体
typedef struct TimerTask {
    long long deadline_ms;  // 绝对时间戳 (毫秒)
    char* prompt;           // 任务内容
    struct TimerTask* next; // 链表指针
} TimerTask;

// 初始化调度器
void scheduler_init(void);

// 添加任务
// delay_seconds: 延迟秒数
// prompt: 任务描述
void scheduler_add_task(int delay_seconds, const char* prompt);

// 获取最近一个任务的等待时间
// 返回值: 
//   > 0: 还有多少毫秒
//   0: 立即执行 (已过期)
//   -1: 没有任务 (无限等待)
long long scheduler_get_next_timeout_ms(void);

// 弹出并返回已到期的任务
// 返回的任务需要调用者 free() 释放 prompt 和结构体本身
// 如果没有到期任务，返回 NULL
TimerTask* scheduler_pop_expired_task(void);

// 获取当前毫秒级时间戳
long long current_timestamp_ms(void);

// 清理所有任务
void scheduler_cleanup(void);

#endif // SCHEDULER_H
