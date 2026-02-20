#include "minunit.h"
#include "utils/sds.h"
#include <string.h>

static char * test_sds_new() {
    sds s = sdsnew("Hello");
    mu_assert("error, sdsnew failed", s != NULL);
    mu_assert("error, sdslen incorrect", sdslen(s) == 5);
    mu_assert("error, string content incorrect", strcmp(s, "Hello") == 0);
    sdsfree(s);
    return 0;
}

static char * test_sds_cat() {
    sds s = sdsnew("Hello");
    s = sdscat(s, " World");
    mu_assert("error, sdscat failed to resize", sdslen(s) == 11);
    mu_assert("error, sdscat content incorrect", strcmp(s, "Hello World") == 0);
    sdsfree(s);
    return 0;
}

static char * test_sds_cpy() {
    sds s = sdsnew("Hello");
    s = sdscpy(s, "World");
    mu_assert("error, sdscpy failed", sdslen(s) == 5);
    mu_assert("error, sdscpy content incorrect", strcmp(s, "World") == 0);
    sdsfree(s);
    return 0;
}

static char * test_sds_printf() {
    sds s = sdsempty();
    s = sdscatprintf(s, "%d %s", 123, "test");
    mu_assert("error, sdscatprintf failed", strcmp(s, "123 test") == 0);
    sdsfree(s);
    return 0;
}

char * test_sds_suite() {
    mu_run_test(test_sds_new);
    mu_run_test(test_sds_cat);
    mu_run_test(test_sds_cpy);
    mu_run_test(test_sds_printf);
    return 0;
}
