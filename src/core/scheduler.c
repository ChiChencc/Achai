#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <sys/time.h>
#include <unistd.h>
#include "scheduler.h"
#include "../utils/logger.h"

static TimerTask* head = NULL;

// 获取当前毫秒级时间戳
long long current_timestamp_ms(void) {
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (long long)tv.tv_sec * 1000 + tv.tv_usec / 1000;
}

void scheduler_init(void) {
    head = NULL;
    LOG_P("Scheduler initialized.");
}

void scheduler_add_task(int delay_seconds, const char* prompt) {
    long long now = current_timestamp_ms();
    long long deadline = now + (long long)delay_seconds * 1000;

    TimerTask* new_task = (TimerTask*)malloc(sizeof(TimerTask));
    if (!new_task) {
        LOG_E("Failed to allocate memory for TimerTask.");
        return;
    }
    new_task->deadline_ms = deadline;
    new_task->prompt = strdup(prompt ? prompt : "Timer triggered");
    new_task->next = NULL;

    // 插入有序链表
    if (!head || head->deadline_ms > deadline) {
        // 插入头部
        new_task->next = head;
        head = new_task;
    } else {
        // 插入中间或尾部
        TimerTask* current = head;
        while (current->next && current->next->deadline_ms <= deadline) {
            current = current->next;
        }
        new_task->next = current->next;
        current->next = new_task;
    }

    LOG_P("Timer added: '%s' in %d seconds.", new_task->prompt, delay_seconds);
}

long long scheduler_get_next_timeout_ms(void) {
    if (!head) {
        return -1; // No tasks
    }

    long long now = current_timestamp_ms();
    long long remaining = head->deadline_ms - now;

    if (remaining < 0) {
        return 0; // Already expired
    }

    return remaining;
}

TimerTask* scheduler_pop_expired_task(void) {
    if (!head) return NULL;

    long long now = current_timestamp_ms();
    
    // 检查头部任务是否过期
    // 允许 50ms 的误差容忍
    if (head->deadline_ms <= now + 50) {
        TimerTask* task = head;
        head = head->next;
        task->next = NULL; // 断开连接
        return task;
    }

    return NULL;
}

void scheduler_cleanup(void) {
    TimerTask* current = head;
    while (current) {
        TimerTask* next = current->next;
        if (current->prompt) free(current->prompt);
        free(current);
        current = next;
    }
    head = NULL;
    LOG_P("Scheduler cleanup done.");
}
