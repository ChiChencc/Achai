#include "minunit.h"
#include <stdio.h>

int tests_run = 0;

/* External Test Suites */
char * test_sds_suite();
char * test_cjson_suite();
char * test_logger_suite();
char * test_context_suite();
char * test_memory_suite();
char * test_agent_suite();
char * test_tools_suite();
char * test_skills_suite();
char * test_json_allocator_suite();

/* Runner */
static char * all_tests() {
    mu_run_test(test_sds_suite);
    mu_run_test(test_cjson_suite);
    mu_run_test(test_logger_suite);
    mu_run_test(test_context_suite);
    mu_run_test(test_memory_suite);
    mu_run_test(test_agent_suite);
    mu_run_test(test_tools_suite);
    mu_run_test(test_skills_suite);
    mu_run_test(test_json_allocator_suite);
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
