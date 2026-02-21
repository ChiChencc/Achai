#include "task_queue.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

void task_queue_init(TaskQueue* queue) {
    queue->head = NULL;
    queue->tail = NULL;
    queue->count = 0;
}

void task_queue_push(TaskQueue* queue, const char* source, const char* content) {
    TaskNode* node = (TaskNode*)malloc(sizeof(TaskNode));
    if (!node) return;
    
    node->source = strdup(source);
    node->content = strdup(content);
    node->next = NULL;
    
    if (queue->tail) {
        queue->tail->next = node;
        queue->tail = node;
    } else {
        queue->head = node;
        queue->tail = node;
    }
    queue->count++;
}

bool task_queue_pop(TaskQueue* queue, char** source_out, char** content_out) {
    if (!queue->head) return false;
    
    TaskNode* node = queue->head;
    
    if (source_out) *source_out = node->source;
    else free(node->source);
    
    if (content_out) *content_out = node->content;
    else free(node->content);
    
    queue->head = node->next;
    if (!queue->head) {
        queue->tail = NULL;
    }
    
    free(node);
    queue->count--;
    return true;
}

bool task_queue_is_empty(TaskQueue* queue) {
    return queue->count == 0;
}

void task_queue_clear(TaskQueue* queue) {
    while (!task_queue_is_empty(queue)) {
        task_queue_pop(queue, NULL, NULL);
    }
}
