#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "iot_config.h"
#include "../utils/cJSON.h"
#include "../utils/logger.h"

#define MAX_IOT_DEVICES 64

static IoTDevice g_devices[MAX_IOT_DEVICES];
static int g_device_count = 0;
static char g_config_path[256] = {0};

static IoTDataType parse_type(const char* type_str) {
    if (strcmp(type_str, "int") == 0) return IOT_TYPE_INT;
    if (strcmp(type_str, "float") == 0) return IOT_TYPE_FLOAT;
    if (strcmp(type_str, "bool") == 0) return IOT_TYPE_BOOL;
    if (strcmp(type_str, "string") == 0) return IOT_TYPE_STRING;
    return IOT_TYPE_UNKNOWN;
}

static IoTAccessMode parse_access(const char* access_str) {
    if (access_str && strcmp(access_str, "write") == 0) return IOT_ACCESS_WRITE;
    if (access_str && strcmp(access_str, "read") == 0) return IOT_ACCESS_READ;
    return IOT_ACCESS_READ; // Default to read
}

int iot_config_load(const char* config_path) {
    if (!config_path) return -1;
    
    strncpy(g_config_path, config_path, sizeof(g_config_path) - 1);
    
    FILE* f = fopen(config_path, "r");
    if (!f) {
        LOG_E("[IoT] Failed to open config file: %s", config_path);
        return -1;
    }
    
    fseek(f, 0, SEEK_END);
    long len = ftell(f);
    fseek(f, 0, SEEK_SET);
    
    char* data = (char*)malloc(len + 1);
    if (!data) {
        fclose(f);
        return -1;
    }
    
    fread(data, 1, len, f);
    data[len] = '\0';
    fclose(f);
    
    cJSON* root = cJSON_Parse(data);
    free(data);
    
    if (!root) {
        LOG_E("[IoT] Failed to parse config JSON");
        return -1;
    }
    
    cJSON* devices = cJSON_GetObjectItem(root, "devices");
    if (!devices || !cJSON_IsArray(devices)) {
        LOG_E("[IoT] Invalid config format: 'devices' array missing");
        cJSON_Delete(root);
        return -1;
    }
    
    g_device_count = 0;
    cJSON* item = NULL;
    cJSON_ArrayForEach(item, devices) {
        if (g_device_count >= MAX_IOT_DEVICES) {
            LOG_W("[IoT] Max devices limit reached (%d)", MAX_IOT_DEVICES);
            break;
        }
        
        IoTDevice* dev = &g_devices[g_device_count];
        memset(dev, 0, sizeof(IoTDevice));
        
        cJSON* name = cJSON_GetObjectItem(item, "name");
        cJSON* topic = cJSON_GetObjectItem(item, "topic");
        cJSON* type = cJSON_GetObjectItem(item, "type");
        cJSON* unit = cJSON_GetObjectItem(item, "unit");
        cJSON* access = cJSON_GetObjectItem(item, "access");
        
        if (name && name->valuestring) strncpy(dev->name, name->valuestring, sizeof(dev->name) - 1);
        
        // Load topic
        if (topic && topic->valuestring) strncpy(dev->topic, topic->valuestring, sizeof(dev->topic) - 1);
        
        if (type && type->valuestring) dev->type = parse_type(type->valuestring);
        if (unit && unit->valuestring) strncpy(dev->unit, unit->valuestring, sizeof(dev->unit) - 1);
        if (access && access->valuestring) dev->access = parse_access(access->valuestring);
        else dev->access = IOT_ACCESS_READ; // Default

        if (strlen(dev->topic) == 0) {
             LOG_W("[IoT] Device '%s' missing topic, skipping", dev->name);
             continue;
        }
        
        g_device_count++;
    }
    
    cJSON_Delete(root);
    LOG_I("[IoT] Loaded %d devices from %s", g_device_count, config_path);
    return 0;
}

const IoTDevice* iot_config_get_device_by_topic(const char* topic) {
    for (int i = 0; i < g_device_count; i++) {
        if (strcmp(g_devices[i].topic, topic) == 0) {
            return &g_devices[i];
        }
    }
    return NULL;
}

const IoTDevice* iot_config_get_device_by_name(const char* name) {
    for (int i = 0; i < g_device_count; i++) {
        if (strcmp(g_devices[i].name, name) == 0) {
            return &g_devices[i];
        }
    }
    return NULL;
}

const IoTDevice* iot_config_get_all_devices(int* count) {
    if (count) *count = g_device_count;
    return g_devices;
}

int iot_config_reload(void) {
    if (strlen(g_config_path) == 0) return -1;
    return iot_config_load(g_config_path);
}
