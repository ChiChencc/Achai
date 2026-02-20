#include "minunit.h"
#include "utils/logger.h"
#include <stdlib.h>

static char * test_logger_init() {
    // Test default initialization
    // Note: This might affect global state, but it's simple enough
    logger_init();
    // Default level is LOG_LEVEL_USER (0) unless ACHAI_LOGGER env var is set
    // We can't easily check the internal state without modifying logger.c or exposing more API
    // But we can ensure it doesn't crash
    
    LOG_U("Test User Log");
    LOG_P("Test Process Log");
    LOG_D("Test Debug Log");
    
    logger_cleanup();
    return 0;
}

static char * test_logger_levels() {
    g_log_level = LOG_LEVEL_DEBUG;
    mu_assert("error, log level not set to DEBUG", g_log_level == LOG_LEVEL_DEBUG);
    
    g_log_level = LOG_LEVEL_USER;
    mu_assert("error, log level not set to USER", g_log_level == LOG_LEVEL_USER);
    
    return 0;
}

char * test_logger_suite() {
    mu_run_test(test_logger_init);
    mu_run_test(test_logger_levels);
    return 0;
}
