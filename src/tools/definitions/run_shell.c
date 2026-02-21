#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include <errno.h>
#include "tools.h"
#include "utils/logger.h"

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

DEFINE_TOOL(run_shell) {
    GET_ARG_STR(0, cmd);
    
    // Safety check
    if (!is_safe_command(cmd)) {
        RETURN_ERROR("Command blocked by safety policy.");
    }

    LOG_I("Executing shell command: %s", cmd);

    int pipefd[2];
    if (pipe(pipefd) == -1) {
        RETURN_ERROR("Failed to create pipe.");
    }

    pid_t pid = fork();
    if (pid == -1) {
        close(pipefd[0]);
        close(pipefd[1]);
        RETURN_ERROR("Failed to fork.");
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
        }

        // Execute command using /bin/sh -c
        execl("/bin/sh", "sh", "-c", cmd, NULL);
        
        // If execl fails
        perror("execl");
        exit(1);
    } else {
        // Parent process
        close(pipefd[1]); // Close write end

        char* output = (char*)cJSON_malloc(MAX_OUTPUT);
        if (!output) {
            close(pipefd[0]);
            waitpid(pid, NULL, 0);
            RETURN_ERROR("Memory allocation failed.");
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
            cJSON_free(output);
            RETURN_STRING("(No output)");
        }

        return output; // output was cJSON_malloc'd and needs to be returned (ownership transfer)
    }
}
