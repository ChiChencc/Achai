#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "network/llm_client.h"
#include "core/agent.h"
#include "utils/logger.h"

int main(int argc, char* argv[]) {
  // 初始化日志
  logger_init();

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

  while (1) {
      printf(">>> ");
      if (!fgets(input_buf, sizeof(input_buf), stdin)) {
          break; // EOF or error
      }

      // Remove newline
      input_buf[strcspn(input_buf, "\n")] = 0;

      if (strlen(input_buf) == 0) continue;

      if (strcmp(input_buf, "exit") == 0 || strcmp(input_buf, "quit") == 0) {
          break;
      }

      // 使用 Agent 运行 Loop
      char* response = agent_run(agent, input_buf);
      
      if (response) {
          printf("Achai: %s\n", response);
          free(response);
      } else {
          printf("Achai: (No response)\n");
      }
  }

  agent_free(agent);
  return 0;
}
