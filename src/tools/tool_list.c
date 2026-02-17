#include "tools.h"

// Forward declarations of tool implementation functions
char* tool_run_shell(cJSON* args);
char* tool_timer(cJSON* args);
char* tool_alarm(cJSON* args);
char* tool_load_history(cJSON* args);

// Register all available tools
void tools_register_all(void) {
    tools_register(
        "run_shell", 
        "Execute shell command", 
        "[\"command string\"]", 
        tool_run_shell
    );
    
    tools_register(
        "set_timer", 
        "Set a countdown timer. Duration supports '1h30m', '90s', etc.", 
        "[\"duration_str\", \"task_description\"]", 
        tool_timer
    );

    tools_register(
        "set_alarm", 
        "Set an alarm using a structured spec object. Choose ONE mode:\n"
        "1. Relative: {\"mode\": \"relative\", \"offset\": {\"day\": 1, \"month\": 0}, \"time\": \"08:00:00\"} (e.g. 'tomorrow 8am')\n"
        "2. Weekday: {\"mode\": \"weekday\", \"week_offset\": 1, \"target_weekday\": 3, \"time\": \"09:00:00\"} (e.g. 'next wednesday 9am', 1=Mon...7=Sun)\n"
        "3. Absolute: {\"mode\": \"absolute\", \"year\": 2025, \"month\": 10, \"day\": 1, \"time\": \"14:30:00\"}",
        "[spec_object, \"task_description\"]", 
        tool_alarm
    );
    
    tools_register(
        "load_history", 
        "Search chat history for relevant information", 
        "[\"query\"]", 
        tool_load_history
    );
}
