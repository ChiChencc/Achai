#include "tools.h"

// Forward declarations of tool implementation functions
char* tool_run_shell(cJSON* args);

// Register all available tools
void tools_register_all(void) {
    tools_register(
        "run_shell", 
        "Execute shell command", 
        "[\"command string\"]", 
        tool_run_shell
    );
    
    // Add future tools here:
    // tools_register("write_file", "Write to file", "[\"path\", \"content\"]", tool_write_file);
}
