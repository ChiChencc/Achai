#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/select.h>
#include "network/llm_client.h"
#include "core/agent.h"
#include "core/scheduler.h"
#include "core/ipc.h"
#include "network/mqtt_client.h"
#include "network/connectivity.h"
#include "utils/logger.h"
#include "utils/env_loader.h"
#include "utils/bootstrap.h"
#include "utils/json_allocator.h"
#include "core/memory.h"
#include "mcp/manager/manager.h"
#include "tools/tools.h"
#include "core/task_queue.h"
#include "iot/iot_manager.h"

#include <ctype.h>

// Helper to convert string to uppercase
static char* to_upper_string(const char* str) {
    if (!str) return NULL;
    char* upper = strdup(str);
    for (int i = 0; upper[i]; i++) {
        upper[i] = toupper(upper[i]);
    }
    return upper;
}

int main(int argc, char* argv[]) {
    printf("...........................\n");

    // 1. 加载环境变量 (必须最先执行)
    load_dotenv();

    // 2. 初始化运行环境 (检查/创建目录)
    if (bootstrap_init() != 0) {
        fprintf(stderr, "Fatal Error: Failed to initialize runtime environment.\n");
        return 1;
    }

    // 初始化日志
    logger_init();

    // 检查网络连接
    if (check_internet_connection() != 0) {
        LOG_E("No internet connection detected. Please check your network settings.");
        printf("Error: No internet connection detected. Exiting...\n");
        return 1;
    }

    // 初始化 JSON Allocator (接管 cJSON 内存分配)
    json_allocator_init();
    cJSON_Hooks hooks = {
        .malloc_fn = json_malloc,
        .free_fn = json_free
    };
    cJSON_InitHooks(&hooks);

    // 初始化 IoT 模块 (必须在 tools_init 之前)
    if (iot_init() != 0) {
        LOG_W("[Main] IoT init failed.");
    }
    
    // 3. 初始化 Native 工具 (最先注册)
    tools_init();

    // 初始化任务队列
    TaskQueue task_queue;
    task_queue_init(&task_queue);

    // 初始化 MCP (注册 MCP 工具到工具表)
    // 默认不指定配置文件，让 mcp_manager_init 内部处理环境变量
    mcp_manager_init();

    // 初始化 Memory
    const char* db_env = getenv("ACHAI_MEMORY_PATH");
    char db_path[1024];

    if (db_env) {
        // 检查是否是目录（不以 .db 结尾）
        size_t len = strlen(db_env);
        if (len < 3 || strcmp(db_env + len - 3, ".db") != 0) {
            // 是目录，拼接默认文件名
            snprintf(db_path, sizeof(db_path), "%s/%s", db_env, "achai.db");
        } else {
            // 是文件路径，直接使用
            strncpy(db_path, db_env, sizeof(db_path) - 1);
            db_path[sizeof(db_path) - 1] = '\0';
        }
    } else {
        strcpy(db_path, "achai.db");
    }
    
    const char* emb_model = getenv("ACHAI_EMBEDDING_MODEL");
    if (!emb_model) emb_model = "models/all-MiniLM-L6-v2.gguf"; // Default model

    if (memory_init(db_path, emb_model) != 0) {
        LOG_WARN("Memory init failed. History features disabled.");
    } else {
        LOG_INFO("Memory initialized.");
    }

    // 初始化 IPC (管道)
    if (ipc_init() != 0) {
        fprintf(stderr, "Fatal Error: Failed to init IPC.\n");
        return 1;
    }
    int ipc_fd = ipc_get_read_fd();

    // 初始化 MQTT (但不阻塞，后台运行)
    const char* topic_in = getenv("MQTT_TOPIC_IN");
    if (!topic_in) topic_in = "achai/chat/in";

    const char* topic_out = getenv("MQTT_TOPIC_OUT");
    if (!topic_out) topic_out = "achai/chat/out";

    if (mqtt_init() == 0) {
        if (mqtt_connect_broker() == 0) {
            printf("[MQTT] Connected to %s:%s (Client ID: %s)\n", 
                   getenv("MQTT_HOST") ? getenv("MQTT_HOST") : "localhost",
                   getenv("MQTT_PORT") ? getenv("MQTT_PORT") : "1883",
                   getenv("MQTT_CLIENT_ID") ? getenv("MQTT_CLIENT_ID") : "achai_client");
            mqtt_subscribe(topic_in, 1);
            iot_subscribe_all();
        } else {
            LOG_E("[Main] Failed to connect to MQTT broker. Running in offline mode.");
            printf("[MQTT] Connection Failed (Offline Mode)\n");
        }
    } else {
        LOG_E("[Main] Failed to init MQTT.");
        printf("[MQTT] Init Failed\n");
    }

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
        char* provider_upper = to_upper_string(config->provider ? config->provider : "PROVIDER");
        
        fprintf(stderr, "Error: Missing API Key for provider '%s'.\n", config->provider ? config->provider : "unknown");
        fprintf(stderr, "Please set %s_API_KEY in .env or environment.\n", provider_upper);
        
        if (provider_upper) free(provider_upper);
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
    
    int agent_fd = agent_get_notify_fd(agent);

    char input_buf[4096];

    printf("Achai (v2.2 ReAct Async) - Type 'exit' or 'quit' to leave.\n");
    printf("Using Provider: %s, Model: %s, Max Steps: %d\n", 
            config->provider, 
            config->model_id, 
            agent->config.max_steps);
    printf("...........................\n");

    printf(">>> ");
    fflush(stdout);

    while (1) {
        // 检查 MQTT 重连
        if (mqtt_check_reconnect() == 1) {
            printf("[MQTT] Reconnected\n");
            mqtt_subscribe(topic_in, 1);
            iot_subscribe_all();
        }

        fd_set readfds;
        FD_ZERO(&readfds);
        FD_SET(STDIN_FILENO, &readfds);
        if (ipc_fd != -1) {
            FD_SET(ipc_fd, &readfds);
        }
        if (agent_fd != -1) {
            FD_SET(agent_fd, &readfds);
        }

        int max_fd = STDIN_FILENO;
        if (ipc_fd > max_fd) max_fd = ipc_fd;
        if (agent_fd > max_fd) max_fd = agent_fd;

        // 获取下一个超时时间
        long long next_timeout_ms = scheduler_get_next_timeout_ms();
        struct timeval timeout;
        struct timeval* ptimeout = NULL;

        if (next_timeout_ms >= 0) {
            timeout.tv_sec = next_timeout_ms / 1000;
            timeout.tv_usec = (next_timeout_ms % 1000) * 1000;
            ptimeout = &timeout;
        }

        int ret = select(max_fd + 1, &readfds, NULL, NULL, ptimeout);

        if (ret == -1) {
            perror("select");
            break;
        } else if (ret == 0) {
            // 超时，检查是否有过期任务
            TimerTask* task = scheduler_pop_expired_task();
            if (task) {
                printf("\n[Timer Triggered] %s\n", task->prompt);
                
                char task_input[1024];
                snprintf(task_input, sizeof(task_input), "Timer expired: %s", task->prompt);
                
                if (agent_handle_input(agent, "System Event", task_input) == 0) {
                    // Task submitted
                } else {
                    printf("Achai: Busy. Queuing timer task...\n");
                    task_queue_push(&task_queue, "System Event", task_input);
                }
                
                if (task->prompt) free(task->prompt);
                free(task);
            }
        } else {
            // 1. Agent Notification (LLM Response)
            if (agent_fd != -1 && FD_ISSET(agent_fd, &readfds)) {
                bool is_final = false;
                char* response = agent_handle_completion(agent, &is_final);
                // If response is NULL, it means the agent is still thinking (multi-step) without answer
                // If response is NOT NULL, it means the agent has an answer (intermediate or final)
                
                if (response) {
                    if (is_final) {
                        printf("\nAchai (Final): %s\n", response);
                    } else {
                        printf("\nAchai (Intermediate): %s\n", response);
                    }
                    
                    // Publish to MQTT
                    mqtt_publish(topic_out, response, 1);
                    
                    free(response);
                    
                    if (is_final) {
                        // Check if there are queued tasks
                        if (!task_queue_is_empty(&task_queue)) {
                            char* q_source = NULL;
                            char* q_content = NULL;
                            if (task_queue_pop(&task_queue, &q_source, &q_content)) {
                                printf("\n[Queue] Processing queued task from %s\n", q_source);
                                if (agent_handle_input(agent, q_source, q_content) == 0) {
                                    // Submitted successfully
                                } else {
                                    LOG_E("Failed to submit queued task from %s", q_source);
                                }
                                free(q_source);
                                free(q_content);
                            }
                        } else {
                            printf(">>> ");
                            fflush(stdout);
                        }
                    }
                }
                // If NULL, do nothing, agent is still running internally
            }

            // 2. IPC 消息 (MQTT)
            if (ipc_fd != -1 && FD_ISSET(ipc_fd, &readfds)) {
                IPCMessage msg;
                if (ipc_read_msg(&msg) > 0) {
                    printf("\n[MQTT] Message Topic: %s\nPayload: %s\n", msg.source, msg.content);
                    
                    // 检查是否为 IoT 消息
                    if (iot_process_message(msg.source, msg.content)) {
                        printf("[IoT] Data updated for %s\n", msg.source);
                    } else {
                        // 普通对话消息
                        if (agent_handle_input(agent, msg.source, msg.content) == 0) {
                            // Task submitted
                        } else {
                            printf("Achai: Busy. Queuing task from %s...\n", msg.source);
                            task_queue_push(&task_queue, msg.source, msg.content);
                            mqtt_publish(topic_out, "System: Agent is busy. Task queued.", 1);
                        }
                    }
                }
            }

            // 3. 用户输入 (Stdin)
            if (FD_ISSET(STDIN_FILENO, &readfds)) {
                if (!fgets(input_buf, sizeof(input_buf), stdin)) {
                    break; // EOF
                }

                input_buf[strcspn(input_buf, "\n")] = 0;

                if (strlen(input_buf) == 0) {
                    printf(">>> ");
                    fflush(stdout);
                    continue;
                }

                if (strcmp(input_buf, "exit") == 0 || strcmp(input_buf, "quit") == 0) {
                    break;
                }

                if (agent_handle_input(agent, "User", input_buf) == 0) {
                    // Task submitted
                } else {
                    printf("Achai: Busy. Queuing user task...\n");
                    task_queue_push(&task_queue, "User", input_buf);
                    printf(">>> ");
                    fflush(stdout);
                }
            }
        }
    }

    mcp_manager_cleanup();
    scheduler_cleanup();
    iot_cleanup();
    agent_free(agent);
    memory_cleanup();
    json_allocator_cleanup();
    logger_cleanup(); // Close log file
    return 0;
}
