#include "minunit.h"
#include "core/memory.h"
#include "utils/cJSON.h"
#include <string.h>
#include <stdio.h>
#include <unistd.h>
#include <stdlib.h>

#define TEST_DB "test_memory.db"

static void setup() {
    remove(TEST_DB);
}

static void teardown() {
    memory_cleanup();
    remove(TEST_DB);
}

static char * test_memory_init() {
    setup();
    int rc = memory_init(TEST_DB, NULL);
    mu_assert("error, memory_init failed", rc == 0);
    teardown();
    return 0;
}

static char * test_memory_archive_chat() {
    setup();
    memory_init(TEST_DB, NULL);
    
    MemoryMessage msgs[2];
    msgs[0].role = "user";
    msgs[0].content = "Hello, I am testing memory.";
    msgs[1].role = "assistant";
    msgs[1].content = "Okay, I will remember this.";
    
    int rc = memory_archive_chat(msgs, 2);
    mu_assert("error, archive_chat failed", rc == 0);
    
    // Verify by searching (since we can't easily select without sqlite3 access here, unless we link sqlite3)
    // But memory_search_history is available.
    
    char* results = memory_search_history("testing", 1);
    mu_assert("error, search returned NULL", results != NULL);
    // memory_search_history returns the original content, not the summary
    mu_assert("error, search result content mismatch", strstr(results, "testing memory") != NULL);
    
    cJSON_free(results);
    teardown();
    return 0;
}

static char * test_memory_kv() {
    setup();
    memory_init(TEST_DB, NULL);
    
    // Archive chat should have triggered KV extraction in mock LLM response
    // Mock response: {"extracted_info": {"topic": "mock_test"}}
    
    MemoryMessage msgs[1];
    msgs[0].role = "user";
    msgs[0].content = "Analyze the following conversation"; // Trigger summary mock
    
    memory_archive_chat(msgs, 1);
    
    // Test Get KV
    char* val = memory_get_kv("topic");
    mu_assert("error, get_kv failed", val != NULL);
    mu_assert("error, kv value mismatch", strcmp(val, "mock_test") == 0);
    free(val);
    
    // Test Search KV
    char* search_res = memory_search_kv("mock");
    mu_assert("error, search_kv failed", search_res != NULL);
    mu_assert("error, search_kv content mismatch", strstr(search_res, "mock_test") != NULL);
    cJSON_free(search_res);
    
    teardown();
    return 0;
}

char * test_memory_suite() {
    mu_run_test(test_memory_init);
    mu_run_test(test_memory_archive_chat);
    mu_run_test(test_memory_kv);
    return 0;
}
