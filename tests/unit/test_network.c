#include "minunit.h"
#include "network/llm_client.h"
#include "network_mocks.h"
#include <string.h>

int tests_run = 0;

static char* test_llm_init() {
    // Reset state
    mock_reset();

    // Call init
    llm_init("volcengine", "test-model");

    const LLMConfig* config = llm_get_config();
    mu_assert("Provider should be volcengine", strcmp(config->provider, "volcengine") == 0);
    mu_assert("Model ID should be test-model", strcmp(config->model_id, "test-model") == 0);

    return 0;
}

static char* test_llm_chat() {
    mock_reset();
    llm_init("volcengine", "test-model");

    LLMMessage msg = {ROLE_USER, "Hello"};
    LLMRequest req = {&msg, 1, NULL, 0.7f};

    LLMResponse* resp = llm_chat(&req);
    mu_assert("Response should not be NULL", resp != NULL);
    mu_assert("Response content should be default", strcmp(resp->content, "Default Mock Response") == 0);
    mu_assert("Call count should be 1", mock_get_call_count() == 1);

    llm_free_response(resp);
    return 0;
}

static char* test_llm_chat_retry() {
    mock_reset();
    llm_init("volcengine", "test-model");
    
    // Fail once, then succeed
    mock_set_fail_next_n_calls(1);

    LLMMessage msg = {ROLE_USER, "Retry me"};
    LLMRequest req = {&msg, 1, NULL, 0.7f};

    LLMResponse* resp = llm_chat(&req);
    mu_assert("Response should not be NULL after retry", resp != NULL);
    mu_assert("Call count should be 2 (1 fail + 1 success)", mock_get_call_count() == 2);

    llm_free_response(resp);
    return 0;
}

static char* test_llm_chat_fail() {
    mock_reset();
    llm_init("volcengine", "test-model");

    // Fail many times (more than max retries which is 3)
    // llm_client retries 3 times, total 4 attempts.
    mock_set_fail_next_n_calls(10);

    LLMMessage msg = {ROLE_USER, "Fail me"};
    LLMRequest req = {&msg, 1, NULL, 0.7f};

    LLMResponse* resp = llm_chat(&req);
    mu_assert("Response should be NULL after max retries", resp == NULL);
    // Wait, llm_client attempts 0, 1, 2, 3. Total 4 calls.
    // If mock fails 10 times, call count should be 4.
    mu_assert("Call count should be 4 (max retries exhausted)", mock_get_call_count() == 4);

    return 0;
}

static char* all_tests() {
    mu_run_test(test_llm_init);
    mu_run_test(test_llm_chat);
    mu_run_test(test_llm_chat_retry);
    mu_run_test(test_llm_chat_fail);
    return 0;
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    
    char *result = all_tests();
    if (result != 0) {
        printf("FAILED: %s\n", result);
    }
    else {
        printf("ALL TESTS PASSED\n");
    }
    printf("Tests run: %d\n", tests_run);

    return result != 0;
}
