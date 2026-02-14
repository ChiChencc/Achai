#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include <errno.h>
#include "../tools.h"
#include "../../utils/logger.h"

#define MAX_OUTPUT 4096

// Blacklist of dangerous commands
static const char* BLACKLIST[] = {
    "rm -rf", "mkfs", "dd", "shutdown", "reboot", ":(){:|:&};:", "> /dev/sda", NULL
};

static int is_safe_command(const char* cmd) {
    for (int i = 0; BLACKLIST[i]; i++) {
        if (strstr(cmd, BLACKLIST[i])) return 0;
    }
    return 1;
}

char* tool_run_shell(cJSON* args) {
    cJSON* cmd_item = cJSON_GetArrayItem(args, 0);
    if (!cmd_item || !cJSON_IsString(cmd_item)) {
        return strdup("Error: Invalid arguments. Expected string.");
    }

    const char* cmd = cmd_item->valuestring;
    
    // Safety check
    if (!is_safe_command(cmd)) {
        return strdup("Error: Command blocked by safety policy.");
    }

    LOG_I("Executing shell command: %s", cmd);

    int pipefd[2];
    if (pipe(pipefd) == -1) {
        return strdup("Error: Failed to create pipe.");
    }

    pid_t pid = fork();
    if (pid == -1) {
        close(pipefd[0]);
        close(pipefd[1]);
        return strdup("Error: Failed to fork.");
    }

    if (pid == 0) {
        // Child process
        close(pipefd[0]); // Close read end
        dup2(pipefd[1], STDOUT_FILENO); // Redirect stdout to pipe
        dup2(pipefd[1], STDERR_FILENO); // Redirect stderr to pipe
        close(pipefd[1]);

        // Change directory to ACHAI_WORKSPACE
        const char* workspace = getenv("ACHAI_WORKSPACE");
        if (workspace) {
            if (chdir(workspace) != 0) {
                perror("chdir");
                exit(1);
            }
        } else {
             // Fallback to default
             // chdir("/home/chichen/achai/workspace"); 
             // Ideally this should be configured via .env loader, but here we just check getenv
        }

        // Execute command using /bin/sh -c
        execl("/bin/sh", "sh", "-c", cmd, NULL);
        
        // If execl fails
        perror("execl");
        exit(1);
    } else {
        // Parent process
        close(pipefd[1]); // Close write end

        char* output = malloc(MAX_OUTPUT);
        if (!output) {
            close(pipefd[0]);
            waitpid(pid, NULL, 0);
            return strdup("Error: Memory allocation failed.");
        }

        int total_read = 0;
        int n;
        while ((n = read(pipefd[0], output + total_read, MAX_OUTPUT - total_read - 1)) > 0) {
            total_read += n;
            if (total_read >= MAX_OUTPUT - 1) break;
        }
        output[total_read] = '\0';

        close(pipefd[0]);
        waitpid(pid, NULL, 0);

        if (total_read == 0) {
            free(output);
            return strdup("(No output)");
        }

        return output;
    }
}
