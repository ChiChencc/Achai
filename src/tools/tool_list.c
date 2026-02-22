#include "tools.h"
#include <stdio.h>
#include "../iot/iot_config.h"

// Forward declarations of tool implementation functions
char* tool_run_shell(cJSON* args, void* user_data);
char* tool_read_file(cJSON* args, void* user_data);
char* tool_write_file(cJSON* args, void* user_data);
char* tool_timer(cJSON* args, void* user_data);
char* tool_alarm(cJSON* args, void* user_data);
char* tool_load_history(cJSON* args, void* user_data);
char* tool_my_add(cJSON* args, void* user_data);
char* tool_query_kv_memory(cJSON* args, void* user_data);
char* tool_get_iot_status(cJSON* args, void* user_data);
char* tool_set_iot(cJSON* args, void* user_data);


// Register all available tools
void tools_register_all(void) {
    printf("[TOOL] run_shell\n");
    tools_register(
        "run_shell", 
        "Execute shell command.*Don't use 'echo' to reply to messages.*", 
        "[\"command string\"]", 
        tool_run_shell,
        NULL
    );
    
    printf("[TOOL] read_file\n");
    tools_register(
        "read_file", 
        "Read content from a file. Path can be absolute or relative to workspace.", 
        "[\"file_path\"]", 
        tool_read_file,
        NULL
    );
    
    printf("[TOOL] write_file\n");
    tools_register(
        "write_file", 
        "Write content to a file. Overwrites if exists. Path can be absolute or relative to workspace.", 
        "[\"file_path\", \"content\"]", 
        tool_write_file,
        NULL
    );
    
    printf("[TOOL] set_timer\n");
    tools_register(
        "set_timer",  
        "Set a countdown timer. Duration supports '1h30m', '90s', etc.", 
        "[\"duration_str\", \"task_description\"]", 
        tool_timer,
        NULL
    );

    printf("[TOOL] set_alarm\n");
    tools_register(
        "set_alarm", 
        "Set an alarm using a structured spec object. Choose ONE mode:\n"
        "1. Relative: {\"mode\": \"relative\", \"offset\": {\"day\": 1, \"month\": 0}, \"time\": \"08:00:00\"} (e.g. 'tomorrow 8am')\n"
        "2. Weekday: {\"mode\": \"weekday\", \"week_offset\": 1, \"target_weekday\": 3, \"time\": \"09:00:00\"} (e.g. 'next wednesday 9am', 1=Mon...7=Sun)\n"
        "3. Absolute: {\"mode\": \"absolute\", \"year\": 2025, \"month\": 10, \"day\": 1, \"time\": \"14:30:00\"}",
        "[spec_object, \"task_description\"]", 
        tool_alarm,
        NULL
    );
    
    printf("[TOOL] my_add\n");
    tools_register(
        "my_add", 
        "Add two numbers", 
        "[\"num1\", \"num2\"]", 
        tool_my_add,
        NULL
    );
    
    printf("[TOOL] load_history\n");
    tools_register(
        "load_history", 
        "Search chat history for relevant information.*Only when you can't find anything in the <chat> area that can be used to solve the problem*", 
        "[\"query\"]", 
        tool_load_history,
        NULL
    );
    
    printf("[TOOL] query_kv_memory\n");
    tools_register(
        "query_kv_memory", 
        "Query structured Key-Value memory. Use this to find specific information like user preferences, project configs, etc. Input is a search pattern (fuzzy match).*Only when you can't find anything in the <chat> area that can be used to solve the problem*", 
        "[\"pattern\"]", 
        tool_query_kv_memory,
        NULL
    );

    printf("[TOOL] get_iot_status\n");

    // Dynamically build description with available devices
    static char iot_desc[1024];
    int dev_count = 0;
    const IoTDevice* devices = iot_config_get_all_devices(&dev_count);
    
    strcpy(iot_desc, "Get current status of IoT devices. Argument 'device_name' is optional. Available devices: ");
    for (int i = 0; i < dev_count; i++) {
        // Only list readable devices (or all, since we are getting status)
        // Future: for control tool, filter by IOT_ACCESS_READ_WRITE
        if (i > 0) strcat(iot_desc, ", ");
        strncat(iot_desc, devices[i].name, sizeof(iot_desc) - strlen(iot_desc) - 1);
        
        // Optional: Indicate if it is read-only
        if (devices[i].access == IOT_ACCESS_READ) {
             strncat(iot_desc, "(RO)", sizeof(iot_desc) - strlen(iot_desc) - 1);
        }
    }
    
    tools_register(
        "get_iot_status",
        iot_desc,
        "[\"device_name\"]",
        tool_get_iot_status,
        NULL
    );

    printf("[TOOL] set_iot\n");
    
    // Dynamically build description for controllable devices
    static char set_iot_desc[1024];
    strcpy(set_iot_desc, "Control IoT devices. Available targets: ");
    int writable_count = 0;
    
    for (int i = 0; i < dev_count; i++) {
        if (devices[i].access == IOT_ACCESS_WRITE) {
            if (writable_count > 0) strcat(set_iot_desc, ", ");
            strncat(set_iot_desc, devices[i].name, sizeof(set_iot_desc) - strlen(set_iot_desc) - 1);
            writable_count++;
        }
    }
    
    if (writable_count == 0) {
        strcat(set_iot_desc, "(None available)");
    }

    tools_register(
        "set_iot",
        set_iot_desc,
        "[\"device_name\", \"value\"]",
        tool_set_iot,
        NULL
    );


}
