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
            output = tool->func(args, tool->user_data);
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

    // Load System Prompt from file or fallback to default
    char* sys_prompt = NULL;
    const char* sys_prompt_path = getenv("ACHAI_SYSTEM_PROMPT_PATH");
    
    if (sys_prompt_path) {
        FILE* f = fopen(sys_prompt_path, "r");
        if (f) {
            fseek(f, 0, SEEK_END);
            long length = ftell(f);
            fseek(f, 0, SEEK_SET);
            if (length > 0) {
                sys_prompt = malloc(length + 1);
                if (sys_prompt) {
                    fread(sys_prompt, 1, length, f);
                    sys_prompt[length] = '\0';
                }
            }
            fclose(f);
        } else {
            LOG_E("Failed to open system prompt file: %s", sys_prompt_path);
        }
    }

    if (!sys_prompt) {
        LOG_W("Using hardcoded default system prompt.");
        const char* default_prompt = 
        "你是 Achai 智能体，严格按照 Think->Act->Observe 循环执行。\n"
        "\n"
        "上下文分为多个功能区域，每块区域用途如下：\n"
        "0. sys：系统提示词\n"
        "1. chat：用户与你的对话记录，最新的对话在最下面，请专注于最新的对话。\n"
        "2. task：当前任务分解与进度状态。如果是初次接收任务，请在这里将用户需求拆解为子任务列表；如果是后续循环，请更新任务完成情况。\n"
        "3. skill_list：技能说明，所有技能的概要列表\n"
        "4. skill：技能详细说明与使用逻辑，也就是可选择加载的上下文。你可以自主选择将 skill 加载到这里。一次最好只加载一个技能，避免加载多个技能导致的冲突。可用delete_skill删除已加载的技能。\n"
        "5. tool_list：所有可用工具的描述，包含工具名称、功能、参数和调用格式\n"
        "6. act_result：上一次Act执行返回的结果（包括工具调用或技能加载的结果）\n"
        "7. react：历史任务记录、思考与执行过程，使用 --- 分隔每一个轮次\n"
        "\n"
        "技能使用指南 (Skill Scripts Usage):\n"
        "当加载某个技能后，你可以直接调用该技能目录下包含的脚本文件来执行复杂任务。系统已预置环境变量 $ACHAI_SKILLS_DIR 指向技能根目录。\n"
        "调用格式示例：run_shell args: python3 $ACHAI_SKILLS_DIR/<skill_name>/scripts/<script_name>.py [args...]\n"
        "注意：\n"
        "- 务必使用 $ACHAI_SKILLS_DIR 引用路径，不要使用硬编码的绝对路径。\n"
        "- 执行前必须确保已通过 load_skill 加载了对应的技能，依据skill的引导规范使用脚本。\n"
        "\n"
        "\n"
        "你需要严格按照以下格式返回结果(注意冒号使用英文冒号:)\n"
        "\n"
        "Task: (对于不用涉及Act的任务，无需填写任何Task)\n"
        "- [ ] final_goal. 第一条为所有任务的总目标，深度贯彻所有任务的最终目标，不可偏离。对于简单的任务，只列本条并且直接完成。\n"
        "- [ ] 1. 拆解后的子任务1\n"
        "- [x] 2. 已完成的任务2 (Markdown 格式)\n"
        "\n"
        "Think: 下一步该怎么做的思考，内容为字符串。\n"
        "\n"
        "Act: 你需要采取的行动，内容为标准JSON，一次最多允许出现5个Act（Act1 ~ Act5），不可超出数量限制。\n"
        "一共有三个可选动作：补充skill，删除skill，调用tool。\n"
        "Act部分严格使用以下格式：\n"
        "{\n"
        "  \"Act1\":{\n"
        "    \"action\": \"可选值：use_tool、load_skill、delete_skill\",\n"
        "    \"target\": \"若为load_skill/delete_skill则填目标skill_name；若为use_tool则填目标tool_name\",\n"
        "    \"Args\": []\n"
        "  },\n"
        "  \"Act2\":{},\n"
        "  \"Act3\":{},\n"
        "  \"Act4\":{},\n"
        "  \"Act5\":{}\n"
        "}(没有Act时，可直接填写{})]\n"
        "\n"
        "Observe: 你分析得出的结论，内容为字符串。\n"
        "\n"
        "Finished: 是否完成全部task。填True/False。对于一些简单的，可以直接回答的非任务型对话，直接填True不需要进入循环\n"
        "\n"
        "Answer: 当Finished为True时，此处填写对用户的最终回复内容。";
        sys_prompt = strdup(default_prompt);
    }
    
    context_set_system_prompt(agent->context, sys_prompt);
    free(sys_prompt);
    
    const char* skills_dir = getenv("ACHAI_SKILLS_DIR");
    if (!skills_dir) skills_dir = "skills";

    char* skill_list = skills_get_json_list(skills_dir);
    if (skill_list) {
        context_set_skill_list(agent->context, skill_list);
        free(skill_list);
    } else {
        context_set_skill_list(agent->context, "[]");
    }
    
    // tools_init();  // Removed: Already called in main.c. Calling it here clears MCP tools!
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

    // Reload chat history from JSON to ensure latest state
    int limit = 10;
    const char* env_limit = getenv("ACHAI_CHAT_HISTORY_LIMIT");
    if (env_limit) limit = atoi(env_limit);

    context_clear_chat_history(agent->context);
    int count = 0;
    MemoryMessage* msgs = memory_load_recent_chat(limit, &count);
    if (msgs) {
        for(int i=0; i<count; i++) {
            context_add_chat_message(agent->context, msgs[i].role, msgs[i].content);
            free(msgs[i].role);
            free(msgs[i].content);
        }
        free(msgs);
    }
    LOG_D("Reloaded %d messages from history (limit=%d)", count, limit);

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
    
    // Append to JSON history immediately
    memory_append_chat(role_str, input);

    agent->current_step = 0;
    agent_step(agent);
    
    return 0;
}

char* agent_handle_completion(Agent* agent, bool* is_final) {
    if (is_final) *is_final = false;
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

    // Extract Answer: even if not Finished: True
    // This allows intermediate answers to be sent to user
    char* ans = extract_answer(resp->content);
    if (ans) {
        // If we found an answer, we treat it as something to report
        // But we only stop the loop if Finished: True
        final_answer = ans; 
    }

    if (extract_finished_status(resp->content)) {
        LOG_P("Task Finished (True).");
        if (!final_answer) {
             // Fallback if Finished but no Answer tag (should be rare with good prompt)
             final_answer = strdup(resp->content);
        }
        agent->state = AGENT_STATE_IDLE;
        if (is_final) *is_final = true;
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
        if (is_final) *is_final = true;
    }

    // --- Check for duplicate final_answer if state is not IDLE ---
    // If we are still in loop (state != IDLE), but we have a final_answer (intermediate),
    // we should return it to be printed/sent.
    // BUT, if we are finished (state == IDLE), we also return it.
    // The issue is if we return it now, main.c prints it.
    // Then next loop runs, and eventually finishes, and might print it again?
    // Actually, if we return non-NULL, main.c thinks "task done" ??
    // Wait, main.c logic:
    // if (response) { ... } -> print
    // It does NOT check agent->state.
    
    // So if we return intermediate answer, main.c will print it.
    // The agent is still running (AGENT_STATE_THINKING/ACTING).
    // Main loop will select() again and wait for next pipe message.
    // So this is fine for "streaming" answers.
    
    // However, we need to make sure we don't return the SAME answer twice if the LLM repeats it?
    // The LLM is stateless between steps unless we feed history.
    // We feed history. So LLM shouldn't repeat "Answer: xxx" if we don't ask it to.
    
    // BUT: If Finished=True, we set state=IDLE.
    // If Finished=False, we set state=THINKING (via agent_step).
    
    // There is a risk: agent_step() sets state=THINKING.
    // If we return non-NULL here, main.c prints it.
    // The loop continues.
    
    // What if the user sees "Answer: ..." and thinks it's done?
    // That's UI issue.
    
    // Refined Logic:
    // If we have an answer, we return it.
    // If we are NOT finished, we continue the loop.
    
    if (final_answer) {
        // Append AI answer to JSON history
        // ONLY if we are truly finished? Or intermediate too?
        // If we append intermediate answer, it appears in history.
        // If the task continues, the next prompt will contain this answer.
        // This might confuse the LLM if it sees "AI: [Answer]" but task not finished.
        // Usually "Answer" implies completion.
        
        // Let's only append to history if Finished=True.
        // Intermediate answers are just for user notification.
        if (agent->state == AGENT_STATE_IDLE) {
             memory_append_chat("AI", final_answer);
             
             // Archive logic...
            int threshold = 25;
            int context_size = 5;
            const char* env_threshold = getenv("ACHAI_MEMORY_ARCHIVE_THRESHOLD");
            if (env_threshold) threshold = atoi(env_threshold);
            const char* env_context = getenv("ACHAI_MEMORY_ARCHIVE_CONTEXT");
            if (env_context) context_size = atoi(env_context);
            if (memory_check_and_archive(threshold, context_size, context_size)) {
                LOG_INFO("Chat history archived and trimmed.");
            }
        }
    }

    return final_answer;
}

int agent_get_notify_fd(Agent* agent) {
    return agent->notify_pipe[0];
}

// Deprecated synchronous run
char* agent_run(Agent* agent, const char* role, const char* input) {
    (void)agent;
    (void)role;
    (void)input;
    LOG_W("agent_run is deprecated. Use agent_handle_input instead.");
    return NULL;
}
