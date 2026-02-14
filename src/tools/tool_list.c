#include "tools.h"

// Forward declarations of tool implementation functions
char* tool_run_shell(cJSON* args);
char* tool_timer(cJSON* args);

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
        "Set a timer task. Agent will be woken up after N seconds with the task description.", 
        "[\"seconds\", \"task_description\"]", 
        tool_timer
    );
    
    // Add future tools here:
    // tools_register("write_file", "Write to file", "[\"path\", \"content\"]", tool_write_file);
}
