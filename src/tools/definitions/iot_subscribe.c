#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../network/mqtt_client.h"
#include "../../utils/cJSON.h"

char* tool_iot_subscribe(cJSON* args, void* user_data) {
    (void)user_data;

    // Check argument count
    if (!cJSON_IsArray(args) || cJSON_GetArraySize(args) < 1) {
        return strdup("Error: Missing arguments. Usage: tool_iot_subscribe(topic)");
    }

    cJSON* topic_item = cJSON_GetArrayItem(args, 0);

    if (!cJSON_IsString(topic_item)) {
        return strdup("Error: Argument must be a string.");
    }

    const char* topic = topic_item->valuestring;

    // Call MQTT subscribe
    if (mqtt_subscribe(topic, 1) == 0) {
        char buffer[256];
        snprintf(buffer, sizeof(buffer), "Successfully subscribed to '%s'. Future messages will appear as events.", topic);
        return strdup(buffer);
    } else {
        return strdup("Error: Failed to subscribe. Check MQTT connection.");
    }
}
