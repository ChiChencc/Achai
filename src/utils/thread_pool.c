#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <unistd.h>
#include "thread_pool.h"
#include "logger.h"

static void *thread_pool_worker(void *thread_pool);

thread_pool_t *thread_pool_create(int thread_count, int queue_size) {
    if (thread_count <= 0 || thread_count > 64 || queue_size <= 0 || queue_size > 65535) {
        return NULL;
    }

    thread_pool_t *pool = (thread_pool_t *)malloc(sizeof(thread_pool_t));
    if (pool == NULL) {
        return NULL;
    }

    // 初始化成员
    pool->thread_count = 0;
    pool->queue_size = queue_size;
    pool->head = pool->tail = pool->count = 0;
    pool->shutdown = 0;
    pool->started = 0;

    // 分配线程和队列数组
    pool->threads = (pthread_t *)malloc(sizeof(pthread_t) * thread_count);
    pool->queue = (thread_task_t *)malloc(sizeof(thread_task_t) * queue_size);

    if ((pool->threads == NULL) || (pool->queue == NULL)) {
        if (pool->threads) free(pool->threads);
        if (pool->queue) free(pool->queue);
        free(pool);
        return NULL;
    }

    // 初始化锁和条件变量
    if ((pthread_mutex_init(&(pool->lock), NULL) != 0) ||
        (pthread_cond_init(&(pool->notify), NULL) != 0)) {
        if (pool->threads) free(pool->threads);
        if (pool->queue) free(pool->queue);
        free(pool);
        return NULL;
    }

    // 启动 worker 线程
    for (int i = 0; i < thread_count; i++) {
        if (pthread_create(&(pool->threads[i]), NULL, thread_pool_worker, (void *)pool) != 0) {
            thread_pool_destroy(pool, 0);
            return NULL;
        }
        pool->thread_count++;
        pool->started++;
    }

    return pool;
}

int thread_pool_add(thread_pool_t *pool, thread_func_t function, void *arg) {
    if (pool == NULL || function == NULL) {
        return -1;
    }

    if (pthread_mutex_lock(&(pool->lock)) != 0) {
        return -1;
    }

    int next;
    int err = 0;

    next = (pool->tail + 1) % pool->queue_size;

    do {
        // 检查队列是否已满
        if (pool->count == pool->queue_size) {
            err = -1; // Queue full
            break;
        }

        // 检查是否正在关闭
        if (pool->shutdown) {
            err = -1; // Shutdown
            break;
        }

        // 添加任务
        pool->queue[pool->tail].function = function;
        pool->queue[pool->tail].arg = arg;
        pool->tail = next;
        pool->count += 1;

        // 唤醒一个线程
        if (pthread_cond_signal(&(pool->notify)) != 0) {
            err = -1;
            break;
        }
    } while (0);

    if (pthread_mutex_unlock(&(pool->lock)) != 0) {
        err = -1;
    }

    return err;
}

int thread_pool_destroy(thread_pool_t *pool, int flags) {
    if (pool == NULL) {
        return -1;
    }

    if (pthread_mutex_lock(&(pool->lock)) != 0) {
        return -1;
    }

    do {
        // 设置关闭标志
        if (pool->shutdown) {
            break; // 已经在关闭中
        }
        
        // flags=1 (immediate): 不等待任务完成
        // flags=0 (graceful): 等待队列清空 (暂未实现完全等待，简单设置为关闭)
        // 这里简化逻辑：设置 shutdown，唤醒所有线程
        pool->shutdown = (flags & 1) ? 2 : 1;

        if ((pthread_cond_broadcast(&(pool->notify)) != 0) ||
            (pthread_mutex_unlock(&(pool->lock)) != 0)) {
            break;
        }

        // 等待所有线程结束
        for (int i = 0; i < pool->thread_count; i++) {
            if (pthread_join(pool->threads[i], NULL) != 0) {
                // error joining
            }
        }
    } while (0);

    // 释放资源
    free(pool->threads);
    free(pool->queue);
    pthread_mutex_destroy(&(pool->lock));
    pthread_cond_destroy(&(pool->notify));
    free(pool);

    return 0;
}

static void *thread_pool_worker(void *thread_pool) {
    thread_pool_t *pool = (thread_pool_t *)thread_pool;
    thread_task_t task;

    while (1) {
        // 锁定
        pthread_mutex_lock(&(pool->lock));

        // 等待任务或关闭信号
        while ((pool->count == 0) && (!pool->shutdown)) {
            pthread_cond_wait(&(pool->notify), &(pool->lock));
        }

        if ((pool->shutdown == 1 && pool->count == 0) || (pool->shutdown == 2)) {
            // 退出线程
            break;
        }

        // 取出任务
        task.function = pool->queue[pool->head].function;
        task.arg = pool->queue[pool->head].arg;
        pool->head = (pool->head + 1) % pool->queue_size;
        pool->count -= 1;

        // 解锁
        pthread_mutex_unlock(&(pool->lock));

        // 执行任务
        if (task.function) {
            (*(task.function))(task.arg);
        }
    }

    pool->started--;
    pthread_mutex_unlock(&(pool->lock));
    pthread_exit(NULL);
    return NULL;
}
