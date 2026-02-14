#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <stdbool.h>
#include "agent.h"
#include "context.h"
#include "../skill/skills.h"
#include "../tools/tools.h"
#include "../network/llm_client.h"
#include "../utils/cJSON.h"
#include "../utils/logger.h"

// Forward declaration
static bool parse_and_execute(const char* response, AgentContext* ctx);

// --- Mock Implementations (Internal) ---

// Helper: Extract JSON from text (between Act: and Observe: or end)
// Returns a new allocated string containing the JSON object
static char* extract_act_json(const char* content) {
    const char* start_tag = "Act:";
    const char* start_tag_cn = "Act："; // Chinese colon
    const char* end_tag = "Observe:";
    const char* end_tag_cn = "Observe："; // Chinese colon
    
    char* start = strstr(content, start_tag);
    if (!start) start = strstr(content, start_tag_cn);
    
    if (!start) return NULL;
    
    // Adjust start pointer based on which tag was found
    if (strncmp(start, start_tag, strlen(start_tag)) == 0) {
        start += strlen(start_tag);
    } else {
        start += strlen(start_tag_cn);
    }
    
    // Skip whitespace
    while (*start == ' ' || *start == '\n') start++;
    
    // Find end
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

// Helper: Extract Finished status from text
// Returns true if Finished: True/true found
static bool extract_finished_status(const char* content) {
    if (!content) return false;
    
    const char* tag = "Finished:";
    const char* tag_cn = "Finished："; // Chinese colon
    
    const char* ptr = strstr(content, tag);
    if (!ptr) ptr = strstr(content, tag_cn);
    
    if (!ptr) return false;
    
    // Adjust ptr
    if (strncmp(ptr, tag, strlen(tag)) == 0) {
        ptr += strlen(tag);
    } else {
        ptr += strlen(tag_cn);
    }

    // Skip whitespace
    while (*ptr == ' ') ptr++;
    
    // Check for "True" or "true"
    if (strncasecmp(ptr, "True", 4) == 0) {
        return true;
    }
    
    return false;
}

// Helper: Extract Answer from text
// Returns a new allocated string containing the answer content, or NULL if not found
static char* extract_answer(const char* content) {
    if (!content) return NULL;
    
    const char* tag = "Answer:";
    const char* tag_cn = "Answer："; // Chinese colon
    
    const char* ptr = strstr(content, tag);
    if (!ptr) ptr = strstr(content, tag_cn);
    
    if (!ptr) return NULL;
    
    if (strncmp(ptr, tag, strlen(tag)) == 0) {
        ptr += strlen(tag);
    } else {
        ptr += strlen(tag_cn);
    }

    // Skip whitespace
    while (*ptr == ' ') ptr++;
    
    return strdup(ptr);
}

// Executes a single action and returns a cJSON object representing the result
static cJSON* execute_single_action(const char* action, const char* target, cJSON* args, AgentContext* ctx) {
    cJSON* result_obj = cJSON_CreateObject();
    
    if (strcmp(action, "use_tool") == 0) {
        cJSON_AddStringToObject(result_obj, "tool_name", target);
        
        // Find tool in registry
        Tool* tool = tools_find(target);
        char* output = NULL;
        
        if (tool) {
            // Execute real tool
            LOG_I("Invoking tool: %s", target);
            output = tool->func(args);
        } else {
            // Unknown tool
            char err_buf[256];
            snprintf(err_buf, sizeof(err_buf), "Error: Unknown tool '%s'", target);
            output = strdup(err_buf);
        }
        
        cJSON_AddStringToObject(result_obj, "tool_result", output ? output : "(null)");
        if (output) free(output);

    } else if (strcmp(action, "load_skill") == 0) {
        cJSON_AddStringToObject(result_obj, "action", "load_skill");
        cJSON_AddStringToObject(result_obj, "target", target);
        
        // Real skill loading
        const char* skills_dir = getenv("ACHAI_SKILLS_DIR");
        if (!skills_dir) skills_dir = "skills"; // Fallback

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

// ... (existing parse_and_execute function) ...

// Parses LLM response and executes actions
// Returns true if any action was executed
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
    
    // Iterate Act1 to Act5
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
            // LOG_U shows all Act requests at USER level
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
        context_add_react_step(ctx, REACT_OBSERVE, "Action(s) executed. See <tool_result>.");
        free(results_str);
    }
    
    cJSON_Delete(results_arr);
    return has_action;
}


// --- Agent Lifecycle ---

Agent* agent_init(const char* model_id) {
    Agent* agent = malloc(sizeof(Agent));
    if (!agent) return NULL;

    agent->context = context_init();
    
    // Default max_steps
    agent->config.max_steps = 5;
    
    // Override max_steps from .env if available
    // Try to read ACHAI_MAX_STEPS from environment or .env file
    // Note: Since we don't have a centralized config loader yet, we'll do a simple check here.
    // Ideally, logger_init or main should handle .env loading globally.
    // For now, let's just check getenv assuming .env might be sourced or we parse it manually like in logger.c
    
    // Simple manual .env parsing again (Consider moving this to a utils function later)
    FILE* fp = fopen(".env", "r");
    if (fp) {
        char line[256];
        while (fgets(line, sizeof(line), fp)) {
            line[strcspn(line, "\n")] = 0;
            if (strncmp(line, "ACHAI_MAX_STEPS=", 16) == 0) {
                int val = atoi(line + 16);
                if (val > 0) {
                    agent->config.max_steps = val;
                    // printf("[Agent] Max steps set to %d from .env\n", val);
                }
            }
        }
        fclose(fp);
    }
    
    // Also check actual environment variable (priority over .env file)
    const char* env_steps = getenv("ACHAI_MAX_STEPS");
    if (env_steps) {
        int val = atoi(env_steps);
        if (val > 0) agent->config.max_steps = val;
    }

    // Load ACHAI_WORKSPACE into environment variable for tools to use
    // Re-read .env to find ACHAI_WORKSPACE since we didn't store it yet
    if (fp) fp = fopen(".env", "r"); // Re-open
    else fp = fopen(".env", "r");

    if (fp) {
        char line[256];
        while (fgets(line, sizeof(line), fp)) {
            line[strcspn(line, "\n")] = 0;
            if (strncmp(line, "ACHAI_WORKSPACE=", 16) == 0) {
                char* val = line + 16;
                // Only set if not already set in env
                if (!getenv("ACHAI_WORKSPACE")) {
                    setenv("ACHAI_WORKSPACE", val, 1);
                    // printf("[Agent] Workspace set to %s from .env\n", val);
                }
            } else if (strncmp(line, "ACHAI_SKILLS_DIR=", 17) == 0) {
                char* val = line + 17;
                // Only set if not already set in env
                if (!getenv("ACHAI_SKILLS_DIR")) {
                    setenv("ACHAI_SKILLS_DIR", val, 1);
                }
            }
        }
        fclose(fp);
    }

    agent->config.model_id = model_id ? strdup(model_id) : NULL;

    // 1. System Prompt
    const char* sys_prompt = 
        "你是 Achai 智能体，严格按照 Think->Act->Observe 循环执行。\n"
        "\n"
        "上下文分为多个功能区域，每块区域用途如下：\n"
        "0. sys：系统提示词\n"
        "1. skill_list：技能说明，所有技能的概要列表\n"
        "2. skill：技能详细说明与使用逻辑，也就是可选择加载的上下文。你可以自主选择将 skill 加载到这里。\n"
        "3. tool_list：所有可用工具的描述，包含工具名称、功能、参数和调用格式\n"
        "4. react：历史思考与执行过程，多轮内容使用 --- 分隔\n"
        "5. tool_result：上一次工具调用返回的结果\n"
        "6. chat：用户与你的对话记录\n"
        "\n"
        "技能使用指南 (Skill Scripts Usage):"
        "当加载某个技能后，你可以直接调用该技能目录下包含的脚本文件来执行复杂任务。系统已预置环境变量 $ACHAI_SKILLS_DIR 指向技能根目录。"
        "调用格式示例：run_shell args: python3 $ACHAI_SKILLS_DIR/<skill_name>/scripts/<script_name>.py [args...]"
        "注意："
        "- 务必使用 $ACHAI_SKILLS_DIR 引用路径，不要使用硬编码的绝对路径。"
        "- 执行前请确保已通过 load_skill 加载了对应的技能（虽然脚本物理存在，但逻辑上应先加载上下文）。"
        "\n"
        "你需要严格按照以下格式返回结果(注意冒号使用英文冒号:)：\n"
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
        "Finished: 是否得到可完成任务的结果，已得到将结束任务，未得到将继续任务。填True/False。请仔细思考，你是不是真的要继续任务，继续任务并不能与用户进行交互而只是得到上一轮调用的工具的结果，所以，当你不用任何Act的时候就可以填True了。对于一些简单的，可以直接回答的非任务型对话，直接填True不需要进入循环\n"
        "Answer: 当Finished为True时，此处填写对用户的最终回复内容。";
    
    context_set_system_prompt(agent->context, sys_prompt);
    
    // 2. Real Skill List Loading
    const char* skills_dir = getenv("ACHAI_SKILLS_DIR");
    if (!skills_dir) skills_dir = "skills"; // Fallback to relative "skills"

    char* skill_list = skills_get_json_list(skills_dir);
    if (skill_list) {
        context_set_skill_list(agent->context, skill_list);
        free(skill_list);
    } else {
        // Fallback or empty
        context_set_skill_list(agent->context, "[]");
    }
    
    // 3. Real Tool List Loading
    tools_init(); // Initialize registry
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
    context_free(agent->context);
    if (agent->config.model_id) free(agent->config.model_id);
    free(agent);
}

// --- Main Loop ---

char* agent_run(Agent* agent, const char* user_input) {
    if (!agent || !user_input) return NULL;

    LOG_P("Starting ReAct Loop for: %s", user_input);

    // 0. Add User Input to Chat History
    context_add_chat_message(agent->context, "用户", user_input);
    
    int steps = 0;
    char* final_answer = NULL;

    while (steps < agent->config.max_steps) {
        steps++;
        LOG_P("--- Step %d ---", steps);

        // Update context with step info
        context_set_step_info(agent->context, steps, agent->config.max_steps);

        // 1. Context Construction
        char* prompt = context_to_prompt(agent->context);
        if (!prompt) {
            fprintf(stderr, "Error: Failed to generate prompt.\n");
            break;
        }
        
        // Log the full prompt in debug mode
        LOG_D("Full Prompt:\n%s", prompt);

        // 2. Think (LLM Call)
        LOG_P("Thinking...");
        LLMMessage msg = { .role = ROLE_USER, .content = prompt }; 
        LLMRequest req = {
            .messages = &msg,
            .message_count = 1,
            .model = agent->config.model_id,
            .temperature = 0.1f 
        };

        LLMResponse* resp = llm_chat(&req);
        free(prompt); 

        if (!resp || !resp->content) {
            LOG_E("LLM returned no content.");
            if (resp) llm_free_response(resp);
            break;
        }

        // Only log raw LLM output at Process level or higher
        LOG_P("[LLM Output]\n%s", resp->content);

        // Add Raw Output to ReAct History (Assuming model outputs Think and Act together)
        // Note: In strict ReAct, we might want to split them. 
        // For now, we store the whole turn as "Think" or "Act" depending on content is tricky.
        // Let's store the raw content as REACT_THINK for the history log, 
        // because the prompt generator handles labels.
        // BUT wait, our context_to_prompt adds labels "Think:", "Act:". 
        // If the model output ALREADY contains "Think:", we shouldn't double add.
        // The prompt generator currently adds "Think: ". 
        // If the model output is "Think: ... Act: ...", then we get "Think: Think: ...".
        // FIX: Let's store it as REACT_THINK, but we might need to adjust context_to_prompt 
        // or just let it be verbose for now. 
        // Better: Store it as a generic step.
        context_add_react_step(agent->context, REACT_THINK, resp->content);

        // 3. Parse & Act
        bool executed = parse_and_execute(resp->content, agent->context);
        
        // 4. Check Finished status
        if (extract_finished_status(resp->content)) {
            LOG_P("Task Finished (True).");
            
            // Extract final answer
            char* ans = extract_answer(resp->content);
            if (ans) {
                final_answer = ans;
                // Answer is returned to main loop for printing
            } else {
                final_answer = strdup(resp->content);
            }
            
            llm_free_response(resp); // Don't forget to free
            break;
        }

        if (executed) {
            // Loop continues
        } else {
            LOG_P("No action, continuing loop...");
        }
        
        llm_free_response(resp);
    }

    if (steps >= agent->config.max_steps) {
        LOG_P("Max steps reached.");
        final_answer = strdup("Max steps reached.");
    }
    
    // Add AI response to Chat History
    if (final_answer) {
        context_add_chat_message(agent->context, "AI", final_answer);
    }
    
    return final_answer;
}
