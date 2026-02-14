#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/select.h>
#include "network/llm_client.h"
#include "core/agent.h"
#include "core/scheduler.h"
#include "utils/logger.h"

int main(int argc, char* argv[]) {
    // 初始化日志
    logger_init();

    // 初始化调度器
    scheduler_init();

    // 处理命令行参数
    if (argc > 1) {
        if (strcmp(argv[1], "--list") == 0) {
            llm_list_providers();
            return 0;
        }
        if (argc == 3) {
            // ./Achai <provider> <model_id>
            llm_init(argv[1], argv[2]);
        } else {
            fprintf(stderr, "Usage:\n");
            fprintf(stderr, "  %s --list\n", argv[0]);
            fprintf(stderr, "  %s <provider> <model_id>\n", argv[0]);
            fprintf(stderr, "  %s (uses .env defaults)\n", argv[0]);
            return 1;
        }
    } else {
        // 默认初始化（使用 .env 配置）
        llm_init(NULL, NULL);
    }

    const LLMConfig* config = llm_get_config();
    if (!config->api_key) {
        fprintf(stderr, "Error: Missing API Key for provider '%s'.\n", config->provider ? config->provider : "unknown");
        fprintf(stderr, "Please set %s_API_KEY in .env or environment.\n", config->provider ? config->provider : "PROVIDER");
        return 1;
    }
    
    if (!config->model_id) {
        fprintf(stderr, "Error: Missing Model ID.\n");
        return 1;
    }

    // 初始化 Agent
    Agent* agent = agent_init(config->model_id);
    if (!agent) {
        fprintf(stderr, "Error: Failed to initialize agent.\n");
        return 1;
    }

    char input_buf[4096];

    printf("Achai (v2.2 ReAct) - Type 'exit' or 'quit' to leave.\n");
    printf("Using Provider: %s, Model: %s, Max Steps: %d\n", 
            config->provider, 
            config->model_id, 
            agent->config.max_steps);

    printf(">>> ");
    fflush(stdout);

    while (1) {
        fd_set readfds;
        FD_ZERO(&readfds);
        FD_SET(STDIN_FILENO, &readfds);

        // 获取下一个超时时间
        long long next_timeout_ms = scheduler_get_next_timeout_ms();
        struct timeval timeout;
        struct timeval* ptimeout = NULL;

        if (next_timeout_ms >= 0) {
            timeout.tv_sec = next_timeout_ms / 1000;
            timeout.tv_usec = (next_timeout_ms % 1000) * 1000;
            ptimeout = &timeout;
            // LOG_D("Wait for input or timer: %ld ms", next_timeout_ms);
        } else {
            // LOG_D("Wait for input (no timer)");
        }

        int ret = select(STDIN_FILENO + 1, &readfds, NULL, NULL, ptimeout);

        if (ret == -1) {
            perror("select");
            break;
        } else if (ret == 0) {
            // 超时，检查是否有过期任务
            TimerTask* task = scheduler_pop_expired_task();
            if (task) {
                printf("\n[Timer Triggered] %s\n", task->prompt);
                
                // 构造一个系统通知格式的用户输入
                char task_input[1024];
                snprintf(task_input, sizeof(task_input), "[System Event] Timer expired: %s", task->prompt);
                
                char* response = agent_run(agent, task_input);
                if (response) {
                    printf("Achai: %s\n", response);
                    free(response);
                }
                
                if (task->prompt) free(task->prompt);
                free(task);

                // 重新打印提示符
                printf(">>> ");
                fflush(stdout);
            }
        } else {
            // 用户输入
            if (FD_ISSET(STDIN_FILENO, &readfds)) {
                if (!fgets(input_buf, sizeof(input_buf), stdin)) {
                    break; // EOF
                }

                // Remove newline
                input_buf[strcspn(input_buf, "\n")] = 0;

                if (strlen(input_buf) == 0) {
                    printf(">>> ");
                    fflush(stdout);
                    continue;
                }

                if (strcmp(input_buf, "exit") == 0 || strcmp(input_buf, "quit") == 0) {
                    break;
                }

                char* response = agent_run(agent, input_buf);
                if (response) {
                    printf("Achai: %s\n", response);
                    free(response);
                } else {
                    printf("Achai: (No response)\n");
                }
                
                printf(">>> ");
                fflush(stdout);
            }
        }
    }

    scheduler_cleanup();
    agent_free(agent);
    return 0;
}
