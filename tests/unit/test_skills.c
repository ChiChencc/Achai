#include "minunit.h"
#include "skill/skills.h"
#include "utils/cJSON.h"
#include <sys/stat.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>

#define TMP_SKILLS_DIR "tmp_skills_test"
#define DUMMY_SKILL_NAME "dummy-skill"
#define DUMMY_SKILL_DESC "A dummy skill for testing"
#define DUMMY_SKILL_CONTENT "This is the content of the dummy skill."

static void setup_skills() {
    char path[256];
    
    // Create base directory
    mkdir(TMP_SKILLS_DIR, 0755);

    // Create skill directory
    snprintf(path, sizeof(path), "%s/%s", TMP_SKILLS_DIR, DUMMY_SKILL_NAME);
    mkdir(path, 0755);

    // Create SKILL.md
    snprintf(path, sizeof(path), "%s/%s/SKILL.md", TMP_SKILLS_DIR, DUMMY_SKILL_NAME);
    FILE *fp = fopen(path, "w");
    if (fp) {
        fprintf(fp, "---\n");
        fprintf(fp, "name: %s\n", DUMMY_SKILL_NAME);
        fprintf(fp, "description: %s\n", DUMMY_SKILL_DESC);
        fprintf(fp, "---\n");
        fprintf(fp, "%s", DUMMY_SKILL_CONTENT);
        fclose(fp);
    }
}

static void teardown_skills() {
    char cmd[256];
    snprintf(cmd, sizeof(cmd), "rm -rf %s", TMP_SKILLS_DIR);
    if (system(cmd) != 0) {
        // Ignored
    }
}

static char * test_skills_get_json_list() {
    setup_skills();

    char *json_str = skills_get_json_list(TMP_SKILLS_DIR);
    mu_assert("skills_get_json_list returned NULL", json_str != NULL);

    cJSON *json = cJSON_Parse(json_str);
    mu_assert("failed to parse json list", json != NULL);
    mu_assert("json list is not an array", cJSON_IsArray(json));
    mu_assert("json list size is not 1", cJSON_GetArraySize(json) == 1);

    cJSON *item = cJSON_GetArrayItem(json, 0);
    cJSON *name = cJSON_GetObjectItem(item, "skill_name");
    cJSON *desc = cJSON_GetObjectItem(item, "skill_desc");

    mu_assert("skill_name is missing", cJSON_IsString(name));
    mu_assert("skill_desc is missing", cJSON_IsString(desc));
    
    // Note: implementation uses directory name as skill_name
    mu_assert("skill_name mismatch", strcmp(name->valuestring, DUMMY_SKILL_NAME) == 0);
    mu_assert("skill_desc mismatch", strcmp(desc->valuestring, DUMMY_SKILL_DESC) == 0);

    cJSON_Delete(json);
    cJSON_free(json_str);

    teardown_skills();
    return 0;
}

static char * test_skills_load_content() {
    setup_skills();

    char *json_str = skills_load_content(TMP_SKILLS_DIR, DUMMY_SKILL_NAME);
    mu_assert("skills_load_content returned NULL", json_str != NULL);

    cJSON *json = cJSON_Parse(json_str);
    mu_assert("failed to parse json content", json != NULL);

    cJSON *name = cJSON_GetObjectItem(json, "skill_name");
    cJSON *content = cJSON_GetObjectItem(json, "skill_content");

    mu_assert("skill_name is missing", cJSON_IsString(name));
    mu_assert("skill_content is missing", cJSON_IsString(content));

    mu_assert("skill_name mismatch", strcmp(name->valuestring, DUMMY_SKILL_NAME) == 0);
    
    // The content might contain the front matter as well, depending on implementation.
    // Let's check if it contains our dummy content.
    mu_assert("skill_content mismatch", strstr(content->valuestring, DUMMY_SKILL_CONTENT) != NULL);

    cJSON_Delete(json);
    cJSON_free(json_str);

    teardown_skills();
    return 0;
}

static char * test_skills_invalid_path() {
    char *json_str = skills_get_json_list("non_existent_dir");
    mu_assert("skills_get_json_list should return NULL for invalid path", json_str == NULL);
    return 0;
}

char * test_skills_suite() {
    mu_run_test(test_skills_get_json_list);
    mu_run_test(test_skills_load_content);
    mu_run_test(test_skills_invalid_path);
    return 0;
}
