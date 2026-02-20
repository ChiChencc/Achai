#include "minunit.h"
#include "core/agent.h"
#include "mocks.h"
#include <unistd.h>
#include <string.h>
#include <sys/select.h>
#include <sys/stat.h>
#include <time.h>
#include <stdlib.h>
#include <stdio.h>

static Agent* agent = NULL;
static const char* TEST_DIR = "/tmp/achai_test_agent";

static void setup() {
    mkdir(TEST_DIR, 0777);
    char db_path[256];
    snprintf(db_path, sizeof(db_path), "%s/db.sqlite", TEST_DIR);
    setenv("ACHAI_DB_PATH", db_path, 1);
    
    // Ensure chat history is empty
    char history_path[256];
    snprintf(history_path, sizeof(history_path), "%s/chat_history.json", TEST_DIR);
    remove(history_path);

    agent = agent_init("mock_model");
}

static void teardown() {
    if (agent) {
        agent_free(agent);
        agent = NULL;
    }
    set_mock_llm_response(NULL);
    
    // Cleanup
    char history_path[256];
    snprintf(history_path, sizeof(history_path), "%s/chat_history.json", TEST_DIR);
    remove(history_path);
    rmdir(TEST_DIR);
}

static char* test_agent_lifecycle() {
    setup();
    mu_assert("Agent should not be NULL", agent != NULL);
    mu_assert("Agent state should be IDLE", agent->state == AGENT_STATE_IDLE);
    mu_assert("Agent context should not be NULL", agent->context != NULL);
    teardown();
    return 0;
}

static int wait_for_pipe(int fd, int timeout_ms) {
    fd_set set;
    FD_ZERO(&set);
    FD_SET(fd, &set);

    struct timeval timeout;
    timeout.tv_sec = timeout_ms / 1000;
    timeout.tv_usec = (timeout_ms % 1000) * 1000;

    return select(fd + 1, &set, NULL, NULL, &timeout);
}

static char* test_agent_react_loop() {
    setup();
    
    // 1. Mock LLM response
    const char* mock_response = "Thought: User said hello.\nFinished: True\nAnswer: Hello there!";
    set_mock_llm_response(mock_response);

    // 2. Send input
    int res = agent_handle_input(agent, "user", "Hello");
    mu_assert("agent_handle_input failed", res == 0);
    mu_assert("Agent state should be THINKING", agent->state == AGENT_STATE_THINKING);

    // 3. Wait for completion
    int ready = wait_for_pipe(agent->notify_pipe[0], 2000); // 2s timeout
    mu_assert("Timed out waiting for LLM response", ready > 0);

    // 4. Handle completion
    bool is_final = false;
    char* answer = agent_handle_completion(agent, &is_final);
    mu_assert("Answer should not be NULL", answer != NULL);
    mu_assert("Answer should match", strcmp(answer, "Hello there!") == 0);
    mu_assert("Agent state should be IDLE", agent->state == AGENT_STATE_IDLE);
    mu_assert("Task should be final", is_final == true);
    
    free(answer);
    teardown();
    return 0;
}

char* test_agent_suite() {
    mu_run_test(test_agent_lifecycle);
    mu_run_test(test_agent_react_loop);
    return 0;
}
