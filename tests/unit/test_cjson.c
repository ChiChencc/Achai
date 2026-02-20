#include "minunit.h"
#include "utils/cJSON.h"
#include <string.h>

static char * test_cjson_create() {
    cJSON *root = cJSON_CreateObject();
    mu_assert("error, cJSON_CreateObject failed", root != NULL);
    
    cJSON_AddStringToObject(root, "name", "Achai");
    cJSON_AddNumberToObject(root, "version", 1.0);
    
    cJSON *name = cJSON_GetObjectItem(root, "name");
    mu_assert("error, GetObjectItem name failed", name != NULL);
    mu_assert("error, name type incorrect", cJSON_IsString(name));
    mu_assert("error, name value incorrect", strcmp(name->valuestring, "Achai") == 0);
    
    cJSON *version = cJSON_GetObjectItem(root, "version");
    mu_assert("error, GetObjectItem version failed", version != NULL);
    mu_assert("error, version type incorrect", cJSON_IsNumber(version));
    mu_assert("error, version value incorrect", version->valuedouble == 1.0);
    
    cJSON_Delete(root);
    return 0;
}

static char * test_cjson_parse() {
    const char *json_str = "{\"key\": \"value\", \"arr\": [1, 2, 3]}";
    cJSON *root = cJSON_Parse(json_str);
    mu_assert("error, cJSON_Parse failed", root != NULL);
    
    cJSON *key = cJSON_GetObjectItem(root, "key");
    mu_assert("error, key not found", key != NULL);
    mu_assert("error, key value incorrect", strcmp(key->valuestring, "value") == 0);
    
    cJSON *arr = cJSON_GetObjectItem(root, "arr");
    mu_assert("error, arr not found", arr != NULL);
    mu_assert("error, arr is not array", cJSON_IsArray(arr));
    mu_assert("error, arr size incorrect", cJSON_GetArraySize(arr) == 3);
    
    cJSON_Delete(root);
    return 0;
}

char * test_cjson_suite() {
    mu_run_test(test_cjson_create);
    mu_run_test(test_cjson_parse);
    return 0;
}
