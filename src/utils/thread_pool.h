#ifndef THREAD_POOL_H
#define THREAD_POOL_H

#include <pthread.h>
#include <stdbool.h>

// 任务函数原型
typedef void (*thread_func_t)(void *arg);

// 任务结构体
typedef struct {
    thread_func_t function;
    void *arg;
} thread_task_t;

// 线程池结构体
typedef struct {
    pthread_mutex_t lock;
    pthread_cond_t notify;
    pthread_t *threads;
    thread_task_t *queue;
    int thread_count;
    int queue_size;
    int head;
    int tail;
    int count;
    int shutdown;
    int started;
} thread_pool_t;

/**
 * @brief 创建线程池
 * 
 * @param thread_count 线程数量
 * @param queue_size 任务队列最大长度
 * @return thread_pool_t* 成功返回指针，失败返回 NULL
 */
thread_pool_t *thread_pool_create(int thread_count, int queue_size);

/**
 * @brief 添加任务到线程池
 * 
 * @param pool 线程池指针
 * @param function 任务函数
 * @param arg 任务参数
 * @return int 0: 成功, -1: 失败
 */
int thread_pool_add(thread_pool_t *pool, thread_func_t function, void *arg);

/**
 * @brief 销毁线程池
 * 
 * @param pool 线程池指针
 * @param flags 0: 等待任务完成, 1: 立即销毁
 * @return int 0: 成功, -1: 失败
 */
int thread_pool_destroy(thread_pool_t *pool, int flags);

#endif // THREAD_POOL_H
