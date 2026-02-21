#include "minunit.h"
#include "utils/json_allocator.h"
#include <stdlib.h>
#include <string.h>

static char* test_allocator_basic() {
    json_allocator_init();
    
    // Setup hooks
    cJSON_Hooks hooks = {
        .malloc_fn = json_malloc,
        .free_fn = json_free
    };
    cJSON_InitHooks(&hooks);
    
    // Test small object
    cJSON* obj = cJSON_CreateObject();
    mu_assert("CreateObject failed", obj != NULL);
    
    // Test large object
    cJSON_AddStringToObject(obj, "key", "value");
    
    char large_str[2048];
    memset(large_str, 'A', 2047);
    large_str[2047] = '\0';
    cJSON_AddStringToObject(obj, "large", large_str);
    
    // Test array
    cJSON* arr = cJSON_CreateArray();
    for (int i=0; i<100; i++) {
        cJSON_AddItemToArray(arr, cJSON_CreateNumber(i));
    }
    cJSON_AddItemToObject(obj, "array", arr);
    
    size_t total, active;
    json_allocator_stats(&total, &active);
    mu_assert("Active count should be > 0", active > 0);
    mu_assert("Total allocated should be > 0", total > 0);
    
    size_t active_before_delete = active;
    
    cJSON_Delete(obj);
    
    json_allocator_stats(&total, &active);
    mu_assert("Active count should decrease", active < active_before_delete);
    mu_assert("Active count should be 0", active == 0);
    
    // Cleanup
    cJSON_Hooks default_hooks = { malloc, free };
    cJSON_InitHooks(&default_hooks);
    json_allocator_cleanup();
    
    return 0;
}

static char* test_allocator_tiers() {
    json_allocator_init();
    
    // Direct call to json_malloc to test specific sizes
    
    // 1. Tiny (should go to Pool 32)
    void* p1 = json_malloc(10); 
    mu_assert("p1 alloc failed", p1 != NULL);
    
    // 2. Small (should go to Pool 64) - e.g. cJSON struct size ~56-64
    void* p2 = json_malloc(50);
    mu_assert("p2 alloc failed", p2 != NULL);

    // 3. Medium (should go to Pool 128)
    void* p3 = json_malloc(100);
    mu_assert("p3 alloc failed", p3 != NULL);

    // 4. Large (should go to System Malloc)
    void* p4 = json_malloc(200);
    mu_assert("p4 alloc failed", p4 != NULL);
    
    size_t total, active;
    json_allocator_stats(&total, &active);
    // We allocated 4 items, but only 3 are in pools (p4 is malloc'd)
    mu_assert("Should have 3 active items (p4 is malloc'd)", active == 3);
    
    json_free(p1);
    json_free(p2);
    json_free(p3);
    json_free(p4);
    
    json_allocator_stats(&total, &active);
    mu_assert("Should have 0 active items", active == 0);
    
    json_allocator_cleanup();
    return 0;
}

char* test_json_allocator_suite() {
    mu_run_test(test_allocator_basic);
    mu_run_test(test_allocator_tiers);
    return 0;
}
