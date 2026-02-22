#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "../tools.h"
#include "../../iot/iot_config.h"
#include "../../iot/iot_manager.h"
#include "../../network/mqtt_client.h"
#include "../../iot/iot_db.h"
#include "../../utils/cJSON.h"

char* tool_get_iot_status(cJSON* args, void* user_data) {
    (void)user_data;
    
    // Parse arguments
    // Expects: [ "optional_device_name" ]
    const char* target_name = NULL;
    if (args && cJSON_IsArray(args) && cJSON_GetArraySize(args) > 0) {
        cJSON* item = cJSON_GetArrayItem(args, 0);
        if (item && cJSON_IsString(item)) {
            target_name = item->valuestring;
        }
    }

    // Create result JSON object
    cJSON* root = cJSON_CreateObject();
    cJSON* devices_array = cJSON_CreateArray();
    cJSON_AddItemToObject(root, "devices", devices_array);

    int count = 0;
    const IoTDevice* devices = iot_config_get_all_devices(&count);
    int found = 0;

    for (int i = 0; i < count; i++) {
        // Filter by name if provided
        if (target_name && strlen(target_name) > 0) {
            if (strcmp(devices[i].name, target_name) != 0) {
                continue;
            }
        }

        // Copy device info to query DB
        IoTDevice dev = devices[i]; 
        
        // Get latest state from DB
        // This updates dev.current_value and dev.last_update
        iot_db_get(&dev);
        
        cJSON* item = cJSON_CreateObject();
        cJSON_AddStringToObject(item, "name", dev.name);
        cJSON_AddStringToObject(item, "topic", dev.topic);
        
        // Convert type enum to string
        const char* type_str = "unknown";
        switch (dev.type) {
            case IOT_TYPE_INT: type_str = "int"; break;
            case IOT_TYPE_FLOAT: type_str = "float"; break;
            case IOT_TYPE_BOOL: type_str = "bool"; break;
            case IOT_TYPE_STRING: type_str = "string"; break;
            default: break;
        }
        cJSON_AddStringToObject(item, "type", type_str);
        
        cJSON_AddStringToObject(item, "value", dev.current_value);
        cJSON_AddStringToObject(item, "unit", dev.unit);
        
        char time_str[64] = "N/A";
        if (dev.last_update > 0) {
            struct tm* tm_info = localtime(&dev.last_update);
            if (tm_info) {
                strftime(time_str, sizeof(time_str), "%Y-%m-%d %H:%M:%S", tm_info);
            }
        }
        cJSON_AddStringToObject(item, "last_update", time_str);

        cJSON_AddItemToArray(devices_array, item);
        found++;
    }

    if (target_name && found == 0) {
        cJSON_AddStringToObject(root, "error", "Device not found");
    }

    char* result = cJSON_Print(root);
    cJSON_Delete(root);
    return result;
}

char* tool_set_iot(cJSON* args, void* user_data) {
    (void)user_data;
    
    // Parse arguments: [ "device_name", "value" ]
    if (!args || !cJSON_IsArray(args) || cJSON_GetArraySize(args) < 2) {
        RETURN_ERROR("Missing arguments. Usage: set_iot(\"device_name\", \"value\")");
    }

    GET_ARG_STR(0, device_name);
    
    // Value can be string, number or bool. We convert everything to string first.
    char raw_value[256] = {0};
    cJSON* val_item = cJSON_GetArrayItem(args, 1);
    
    if (cJSON_IsString(val_item)) {
        strncpy(raw_value, val_item->valuestring, sizeof(raw_value) - 1);
    } else if (cJSON_IsNumber(val_item)) {
        snprintf(raw_value, sizeof(raw_value), "%g", val_item->valuedouble);
    } else if (cJSON_IsBool(val_item)) {
        strcpy(raw_value, cJSON_IsTrue(val_item) ? "true" : "false");
    } else {
        RETURN_ERROR("Invalid value type. Must be string, number, or boolean.");
    }

    // 1. Find Device
    const IoTDevice* dev = iot_config_get_device_by_name(device_name);
    if (!dev) {
        RETURN_ERROR("Device not found.");
    }

    // 2. Check Permissions
    if (dev->access != IOT_ACCESS_WRITE) {
        RETURN_ERROR("Device is not configured for write access.");
    }

    // 3. Normalize & Validate Value
    char normalized_value[256] = {0};
    if (iot_normalize_value(dev, raw_value, normalized_value, sizeof(normalized_value)) != 0) {
        char err[512];
        snprintf(err, sizeof(err), "Invalid value '%s' for device type.", raw_value);
        RETURN_ERROR(err);
    }

    // 4. Publish to MQTT
    const char* target_topic = dev->topic;

    if (mqtt_publish(target_topic, normalized_value, 1) != 0) {
        RETURN_ERROR("Failed to publish MQTT message.");
    }

    // 5. Optimistic Update removed as requested (only READ access devices enter DB)
    // The control device itself does not store state in DB.
    // The corresponding status device (if any) will update DB upon receiving MQTT message.

    char msg[512];
    snprintf(msg, sizeof(msg), "Successfully set %s to %s", device_name, normalized_value);
    RETURN_STRING(msg);
}
