#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <stdbool.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include "agent.h"
#include "context.h"
#include "memory.h"
#include "../skill/skills.h"
#include "../tools/tools.h"
#include "../network/llm_client.h"
#include "../utils/cJSON.h"
#include "../utils/logger.h"
#include "../utils/sds.h"

// --- Internal Structures ---

typedef struct {
    char* prompt;
    char* model_id;
    int pipe_fd;
} LLMTaskArgs;

// --- Forward Declarations ---

static bool parse_and_execute(const char* response, AgentContext* ctx);
static void agent_step(Agent* agent);

// --- Helpers ---

// Helper: Extract JSON from text
static char* extract_act_json(const char* content) {
    const char* start_tag = "Act:";
    const char* start_tag_cn = "Act：";
    const char* end_tag = "Observe:";
    const char* end_tag_cn = "Observe：";
    
    char* start = strstr(content, start_tag);
    if (!start) start = strstr(content, start_tag_cn);
    
    if (!start) return NULL;
    
    if (strncmp(start, start_tag, strlen(start_tag)) == 0) {
        start += strlen(start_tag);
    } else {
        start += strlen(start_tag_cn);
    }
    
    while (*start == ' ' || *start == '\n') start++;
    
    char* end = strstr(start, end_tag);
    if (!end) end = strstr(start, end_tag_cn);
    
    size_t len;
    if (end) {
        len = end - start;
    } else {
        len = strlen(start);
    }
    
    char* json_str = malloc(len + 1);
    strncpy(json_str, start, len);
    json_str[len] = '\0';
    
    return json_str;
}

static bool extract_finished_status(const char* content) {
    if (!content) return false;
    const char* tag = "Finished:";
    const char* tag_cn = "Finished：";
    const char* ptr = strstr(content, tag);
    if (!ptr) ptr = strstr(content, tag_cn);
    if (!ptr) return false;
    
    if (strncmp(ptr, tag, strlen(tag)) == 0) ptr += strlen(tag);
    else ptr += strlen(tag_cn);

    while (*ptr == ' ') ptr++;
    if (strncasecmp(ptr, "True", 4) == 0) return true;
    return false;
}

static char* extract_answer(const char* content) {
    if (!content) return NULL;
    const char* tag = "Answer:";
    const char* tag_cn = "Answer：";
    const char* ptr = strstr(content, tag);
    if (!ptr) ptr = strstr(content, tag_cn);
    if (!ptr) return NULL;
    
    if (strncmp(ptr, tag, strlen(tag)) == 0) ptr += strlen(tag);
    else ptr += strlen(tag_cn);

    while (*ptr == ' ') ptr++;
    return strdup(ptr);
}

static char* extract_task_block(const char* content) {
    if (!content) return NULL;
    const char* start_tag = "Task:";
    const char* start_tag_cn = "Task：";
    const char* next_tag1 = "Think:";
    const char* next_tag2 = "Act:";
    
    char* start = strstr(content, start_tag);
    if (!start) start = strstr(content, start_tag_cn);
    if (!start) return NULL;
    
    if (strncmp(start, start_tag, strlen(start_tag)) == 0) start += strlen(start_tag);
    else start += strlen(start_tag_cn);
    
    while (*start == ' ' || *start == '\n' || *start == '\r') start++;
    
    char* end = strstr(start, next_tag1);
    char* end2 = strstr(start, next_tag2);
    
    if (end && end2) end = (end < end2) ? end : end2;
    else if (!end) end = end2;
    
    size_t len;
    if (end) len = end - start;
    else len = strlen(start);
    
    while (len > 0 && (start[len-1] == ' ' || start[len-1] == '\n' || start[len-1] == '\r')) len--;
    
    if (len == 0) return NULL;
    
    char* task_content = malloc(len + 1);
    strncpy(task_content, start, len);
    task_content[len] = '\0';
    return task_content;
}

static cJSON* execute_single_action(const char* action, const char* target, cJSON* args, AgentContext* ctx) {
    cJSON* result_obj = cJSON_CreateObject();
    
    if (strcmp(action, "use_tool") == 0) {
        cJSON_AddStringToObject(result_obj, "tool_name", target);
        if (args) cJSON_AddItemToObject(result_obj, "input_args", cJSON_Duplicate(args, 1));
        else cJSON_AddArrayToObject(result_obj, "input_args");

        Tool* tool = tools_find(target);
        char* output = NULL;
        
        if (tool) {
            LOG_I("Invoking tool: %s", target);
            output = tool->func(args);
        } else {
            char err_buf[256];
            snprintf(err_buf, sizeof(err_buf), "Error: Unknown tool '%s'", target);
            output = strdup(err_buf);
        }
        
        cJSON_AddStringToObject(result_obj, "tool_result", output ? output : "(null)");
        if (output) free(output);

    } else if (strcmp(action, "load_skill") == 0) {
        cJSON_AddStringToObject(result_obj, "action", "load_skill");
        cJSON_AddStringToObject(result_obj, "target", target);
        
        const char* skills_dir = getenv("ACHAI_SKILLS_DIR");
        if (!skills_dir) skills_dir = "skills";

        char* skill_json = skills_load_content(skills_dir, target);
        if (skill_json) {
            context_set_loaded_skills(ctx, skill_json);
            cJSON_AddStringToObject(result_obj, "status", "success");
            free(skill_json);
        } else {
            cJSON_AddStringToObject(result_obj, "status", "error");
            cJSON_AddStringToObject(result_obj, "message", "Skill not found");
        }
        
    } else if (strcmp(action, "delete_skill") == 0) {
        cJSON_AddStringToObject(result_obj, "action", "delete_skill");
        cJSON_AddStringToObject(result_obj, "target", target);
        context_set_loaded_skills(ctx, NULL);
        cJSON_AddStringToObject(result_obj, "status", "success");
    } else {
        cJSON_AddStringToObject(result_obj, "error", "Unknown action type");
    }
    return result_obj;
}

static bool parse_and_execute(const char* response, AgentContext* ctx) {
    char* json_str = extract_act_json(response);
    if (!json_str) return false;
    
    LOG_P("Extracted Act JSON: %s", json_str);
    cJSON* root = cJSON_Parse(json_str);
    free(json_str);
    if (!root) {
        LOG_P("Failed to parse Act JSON.");
        return false;
    }
    
    cJSON* results_arr = cJSON_CreateArray();
    bool has_action = false;
    
    for (int i = 1; i <= 5; i++) {
        char key[10];
        snprintf(key, sizeof(key), "Act%d", i);
        cJSON* act = cJSON_GetObjectItem(root, key);
        if (!act) continue;
        
        cJSON* action = cJSON_GetObjectItem(act, "action");
        cJSON* target = cJSON_GetObjectItem(act, "target");
        cJSON* args = cJSON_GetObjectItem(act, "Args");
        
        if (action && target && cJSON_IsString(action) && cJSON_IsString(target)) {
            has_action = true;
            char* args_str = args ? cJSON_PrintUnformatted(args) : strdup("[]");
            LOG_U("Act Request: %s -> %s | Args: %s", action->valuestring, target->valuestring, args_str);
            if (args_str) free(args_str);
            
            cJSON* result = execute_single_action(action->valuestring, target->valuestring, args, ctx);
            cJSON_AddItemToArray(results_arr, result);
        }
    }
    cJSON_Delete(root);
    
    if (has_action) {
        char* results_str = cJSON_PrintUnformatted(results_arr);
        context_set_tool_result(ctx, results_str);
        context_add_react_step(ctx, REACT_OBSERVE, "Action(s) executed. See <act_result>.");
        free(results_str);
    }
    cJSON_Delete(results_arr);
    return has_action;
}

// --- Thread Pool Worker ---

static void llm_task_worker(void* arg) {
    LLMTaskArgs* args = (LLMTaskArgs*)arg;
    
    LLMMessage msg = { .role = ROLE_USER, .content = args->prompt }; 
    LLMRequest req = {
        .messages = &msg,
        .message_count = 1,
        .model = args->model_id,
        .temperature = 0.1f 
    };

    // Blocking Call
    LLMResponse* resp = llm_chat(&req);
    
    // Notify Main Thread
    if (write(args->pipe_fd, &resp, sizeof(LLMResponse*)) != sizeof(LLMResponse*)) {
        LOG_E("Failed to write LLM response to pipe");
        if (resp) llm_free_response(resp);
    }

    // Cleanup Args
    sdsfree(args->prompt);
    free(args->model_id);
    free(args);
}

// --- Agent Lifecycle ---

Agent* agent_init(const char* model_id) {
    Agent* agent = malloc(sizeof(Agent));
    if (!agent) return NULL;

    agent->context = context_init();
    agent->config.max_steps = 5;
    agent->current_step = 0;
    agent->state = AGENT_STATE_IDLE;
    
    // Thread Pool (4 threads)
    agent->pool = thread_pool_create(4, 10);
    if (!agent->pool) {
        LOG_E("Failed to create thread pool");
        free(agent);
        return NULL;
    }

    // Pipe
    if (pipe(agent->notify_pipe) != 0) {
        LOG_E("Failed to create notify pipe");
        thread_pool_destroy(agent->pool, 0);
        free(agent);
        return NULL;
    }
    
    // Set pipe to non-blocking
    int flags = fcntl(agent->notify_pipe[0], F_GETFL, 0);
    fcntl(agent->notify_pipe[0], F_SETFL, flags | O_NONBLOCK);
    
    // ... (Same Config Logic as before) ...
    const char* env_steps = getenv("ACHAI_MAX_STEPS");
    if (env_steps) {
        int val = atoi(env_steps);
        if (val > 0) agent->config.max_steps = val;
    }

    if (!getenv("ACHAI_SKILLS_DIR")) {
        setenv("ACHAI_SKILLS_DIR", "skills", 1);
    }

    agent->config.model_id = model_id ? strdup(model_id) : NULL;

    // ... (System Prompt, Skills, Tools initialization same as before) ...
    const char* sys_prompt = 
        "你是 Achai 智能体，严格按照 Think->Act->Observe 循环执行。\n"
        "\n"
        "上下文分为多个功能区域，每块区域用途如下：\n"
        "0. sys：系统提示词\n"
        "1. chat：用户与你的对话记录\n"
        "2. task：当前任务分解与进度状态。如果是初次接收任务，请在这里将用户需求拆解为子任务列表；如果是后续循环，请更新任务完成情况。\n"
        "3. skill_list：技能说明，所有技能的概要列表\n"
        "4. skill：技能详细说明与使用逻辑，也就是可选择加载的上下文。你可以自主选择将 skill 加载到这里。\n"
        "5. tool_list：所有可用工具的描述，包含工具名称、功能、参数和调用格式\n"
        "6. act_result：上一次Act执行返回的结果（包括工具调用或技能加载的结果）\n"
        "7. react：历史思考与执行过程，多轮内容使用 --- 分隔\n"
        "\n"
        "技能使用指南 (Skill Scripts Usage):"
        "当加载某个技能后，你可以直接调用该技能目录下包含的脚本文件来执行复杂任务。系统已预置环境变量 $ACHAI_SKILLS_DIR 指向技能根目录。"
        "调用格式示例：run_shell args: python3 $ACHAI_SKILLS_DIR/<skill_name>/scripts/<script_name>.py [args...]"
        "注意："
        "- 务必使用 $ACHAI_SKILLS_DIR 引用路径，不要使用硬编码的绝对路径。"
        "- 执行前请确保已通过 load_skill 加载了对应的技能（虽然脚本物理存在，但逻辑上应先加载上下文）。"
        "\n"
        "你需要严格按照以下格式返回结果(注意冒号使用英文冒号:)：\n"
        "Task: \n"
        "- [ ] 1. 拆解后的子任务1\n"
        "- [x] 2. 已完成的任务2 (Markdown 格式)\n"
        "Think: 下一步该怎么做的思考，内容为字符串。\n"
        "Act: 你需要采取的行动，内容为标准JSON，一次最多允许出现5个Act（Act1 ~ Act5），不可超出数量限制。\n"
        "一共有三个可选动作：补充skill，删除skill，调用tool。\n"
        "Act部分严格使用以下格式：\n"
        "{\n"
        "  \"Act1\":{\n"
        "    \"action\": \"可选值：use_tool、load_skill、delete_skill\",\n"
        "    \"target\": \"若为load_skill/delete_skill则填目标skill_id；若为use_tool则填目标tool_name\",\n"
        "    \"Args\": []\n"
        "  },\n"
        "  \"Act2\":{},\n"
        "  \"Act3\":{},\n"
        "  \"Act4\":{},\n"
        "  \"Act5\":{}\n"
        "}\n"
        "Observe: 你分析得出的结论，内容为字符串。\n"
        "Finished: 是否完成全部task。填True/False。对于一些简单的，可以直接回答的非任务型对话，直接填True不需要进入循环\n"
        "Answer: 当Finished为True时，此处填写对用户的最终回复内容。";
    
    context_set_system_prompt(agent->context, sys_prompt);
    
    const char* skills_dir = getenv("ACHAI_SKILLS_DIR");
    if (!skills_dir) skills_dir = "skills";

    char* skill_list = skills_get_json_list(skills_dir);
    if (skill_list) {
        context_set_skill_list(agent->context, skill_list);
        free(skill_list);
    } else {
        context_set_skill_list(agent->context, "[]");
    }
    
    tools_init();
    char* tool_list = tools_get_descriptions();
    if (tool_list) {
        context_set_tool_list(agent->context, tool_list);
        free(tool_list);
    } else {
        context_set_tool_list(agent->context, "[]");
    }

    return agent;
}

void agent_free(Agent* agent) {
    if (!agent) return;
    
    if (agent->pool) thread_pool_destroy(agent->pool, 0);
    if (agent->notify_pipe[0] != -1) {
        close(agent->notify_pipe[0]);
        close(agent->notify_pipe[1]);
    }
    
    context_free(agent->context);
    if (agent->config.model_id) free(agent->config.model_id);
    free(agent);
}

// --- Async State Machine ---

static void agent_step(Agent* agent) {
    if (agent->current_step >= agent->config.max_steps) {
        LOG_P("Max steps reached.");
        // Should we notify main loop that we are done?
        // But we don't have a final answer from LLM yet. 
        // We just stop.
        // For simplicity, let's treat it as finished without answer.
        // Or we could create a fake LLMResponse "Max steps reached".
        agent->state = AGENT_STATE_FINISHED;
        // In real async, we should probably notify main loop via callback or just leave it.
        // But main loop won't know unless we write to pipe?
        // Let's assume the user will see "Thinking..." forever if we don't do something.
        // But here we are just submitting a task.
        return;
    }

    agent->current_step++;
    LOG_P("--- Step %d ---", agent->current_step);

    context_set_step_info(agent->context, agent->current_step, agent->config.max_steps);
    char* prompt = context_to_prompt(agent->context);
    
    if (!prompt) {
        LOG_E("Failed to generate prompt");
        agent->state = AGENT_STATE_IDLE; // Reset
        return;
    }

    LOG_D("Full Prompt:\n%s", prompt);
    LOG_P("Thinking... (Async)");

    // Create Task
    LLMTaskArgs* args = malloc(sizeof(LLMTaskArgs));
    args->prompt = prompt; // Transferred ownership
    args->model_id = agent->config.model_id ? strdup(agent->config.model_id) : NULL;
    args->pipe_fd = agent->notify_pipe[1];

    thread_pool_add(agent->pool, llm_task_worker, args);
    agent->state = AGENT_STATE_THINKING;
}

int agent_handle_input(Agent* agent, const char* role, const char* input) {
    if (!agent || !input) return -1;
    
    if (agent->state == AGENT_STATE_THINKING) {
        LOG_W("Agent is busy thinking. Ignoring input.");
        return -1;
    }

    const char* role_str = role ? role : "User";
    LOG_P("Starting ReAct Loop for [%s]: %s", role_str, input);

    context_clear_react_history(agent->context);
    context_set_tool_result(agent->context, NULL);
    context_set_task_status(agent->context, NULL);
    context_add_chat_message(agent->context, role_str, input);
    
    // Append to JSON history immediately
    memory_append_chat(role_str, input);

    agent->current_step = 0;
    agent_step(agent);
    
    return 0;
}

char* agent_handle_completion(Agent* agent) {
    if (agent->state != AGENT_STATE_THINKING) return NULL;

    LLMResponse* resp = NULL;
    ssize_t n = read(agent->notify_pipe[0], &resp, sizeof(LLMResponse*));
    
    if (n != sizeof(LLMResponse*) || !resp) {
        LOG_E("Failed to read LLM response from pipe");
        agent->state = AGENT_STATE_IDLE;
        return strdup("System Error: LLM response failed.");
    }

    if (!resp->content) {
        LOG_E("LLM returned no content.");
        llm_free_response(resp);
        agent->state = AGENT_STATE_IDLE;
        return strdup("System Error: LLM returned empty.");
    }

    LOG_P("[LLM Output]\n%s", resp->content);

    // Process Response (Task, Think, Act)
    char* new_task_status = extract_task_block(resp->content);
    if (new_task_status) {
        LOG_P("Updating Task Status:\n%s", new_task_status);
        context_set_task_status(agent->context, new_task_status);
        
        char* task_log = malloc(strlen("Task: \n") + strlen(new_task_status) + 1);
        sprintf(task_log, "Task: \n%s", new_task_status);
        context_add_react_step(agent->context, REACT_TASK, task_log);
        free(task_log);
        free(new_task_status);
    }

    char* think_start = strstr(resp->content, "Think:");
    if (think_start) {
        context_add_react_step(agent->context, REACT_THINK, think_start);
    } else {
        if (!new_task_status) {
             context_add_react_step(agent->context, REACT_THINK, resp->content);
        }
    }

    bool executed = parse_and_execute(resp->content, agent->context);
    char* final_answer = NULL;

    if (extract_finished_status(resp->content)) {
        LOG_P("Task Finished (True).");
        char* ans = extract_answer(resp->content);
        final_answer = ans ? ans : strdup(resp->content);
        agent->state = AGENT_STATE_IDLE;
    } else {
        if (!executed) {
            LOG_P("No action, continuing loop...");
        }
        // Continue loop
        agent_step(agent);
    }

    llm_free_response(resp);
    
    // Check max steps if we just looped and failed to submit new task?
    // agent_step checks max_steps.
    if (agent->state == AGENT_STATE_FINISHED) {
        agent->state = AGENT_STATE_IDLE;
        if (!final_answer) final_answer = strdup("Max steps reached.");
    }

    if (final_answer) {
        context_add_chat_message(agent->context, "AI", final_answer);

        // JSON History: Append new turn
        // The user input was already added in agent_handle_input, but we need to capture it?
        // Actually agent_handle_input added it to context. 
        // We should append to JSON file when they are added to context or here?
        // Better to append here to ensure we only save completed turns? 
        // OR append user input when received, and AI answer when generated.
        
        // Let's find the last user input.
        // Traverse context->chat_history to find the last USER message.
        // This is a bit inefficient but safe.
        ChatMessage* last_user = NULL;
        ChatMessage* curr = agent->context->chat_history;
        while(curr) {
            if (strcmp(curr->role, "User") == 0 || strcmp(curr->role, "user") == 0) {
                last_user = curr;
            }
            curr = curr->next;
        }
        
        // Wait, agent_handle_input added the message.
        // We can just append the AI answer here.
        // BUT, if we restart between User Input and AI Answer, we might have a dangling user input in JSON?
        // That's acceptable.
        
        // Let's modify agent_handle_input to append User message.
        // And here we append AI message.
        
        memory_append_chat("AI", final_answer);
        
        // Check for archiving (Threshold, Keep, Overlap)
        // Default: Threshold=25, Keep=5, Overlap=5
        int threshold = 25;
        int keep = 5;
        int overlap = 5;

        const char* env_threshold = getenv("ACHAI_MEMORY_ARCHIVE_THRESHOLD");
        if (env_threshold) threshold = atoi(env_threshold);

        const char* env_keep = getenv("ACHAI_MEMORY_ARCHIVE_KEEP");
        if (env_keep) keep = atoi(env_keep);

        const char* env_overlap = getenv("ACHAI_MEMORY_ARCHIVE_OVERLAP");
        if (env_overlap) overlap = atoi(env_overlap);

        if (memory_check_and_archive(threshold, keep, overlap)) {
            // If archived, we should probably clear/reload context?
            // Or just leave context as is? 
            // If we don't clear context, it will keep growing until max steps?
            // ReAct agent usually clears context on new task? 
            // No, chat_history persists.
            
            // If we archived old messages from JSON, we should also remove them from memory context
            // to keep them in sync.
            // Reload context from JSON (which now has only `keep` messages)
            
            context_clear_chat_history(agent->context);
            int count = 0;
            MemoryMessage* msgs = memory_load_recent_chat(keep, &count);
            if (msgs) {
                for(int i=0; i<count; i++) {
                    context_add_chat_message(agent->context, msgs[i].role, msgs[i].content);
                    free(msgs[i].role);
                    free(msgs[i].content);
                }
                free(msgs);
            }
            LOG_INFO("Context refreshed after archiving (keep=%d).", keep);
        }
    }

    return final_answer;
}

int agent_get_notify_fd(Agent* agent) {
    return agent->notify_pipe[0];
}

// Deprecated synchronous run
char* agent_run(Agent* agent, const char* role, const char* input) {
    LOG_W("agent_run is deprecated. Use agent_handle_input instead.");
    return NULL;
}
