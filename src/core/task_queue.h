#ifndef CORE_TASK_QUEUE_H
#define CORE_TASK_QUEUE_H

#include <stdbool.h>

typedef struct TaskNode {
    char* source;   // e.g. "User", "MQTT/topic"
    char* content;  // The actual message
    struct TaskNode* next;
} TaskNode;

typedef struct {
    TaskNode* head;
    TaskNode* tail;
    int count;
} TaskQueue;

void task_queue_init(TaskQueue* queue);
void task_queue_push(TaskQueue* queue, const char* source, const char* content);
bool task_queue_pop(TaskQueue* queue, char** source_out, char** content_out);
bool task_queue_is_empty(TaskQueue* queue);
void task_queue_clear(TaskQueue* queue);

#endif // CORE_TASK_QUEUE_H
