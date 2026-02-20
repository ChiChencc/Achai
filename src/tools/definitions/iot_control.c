#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../network/mqtt_client.h"
#include "../../utils/cJSON.h"

char* tool_iot_control(cJSON* args, void* user_data) {
    (void)user_data;

    // Check argument count
    if (!cJSON_IsArray(args) || cJSON_GetArraySize(args) < 2) {
        return strdup("Error: Missing arguments. Usage: tool_iot_control(topic, payload)");
    }

    cJSON* topic_item = cJSON_GetArrayItem(args, 0);
    cJSON* payload_item = cJSON_GetArrayItem(args, 1);

    if (!cJSON_IsString(topic_item) || !cJSON_IsString(payload_item)) {
        return strdup("Error: Arguments must be strings.");
    }

    const char* topic = topic_item->valuestring;
    const char* payload = payload_item->valuestring;

    // Call MQTT publish
    if (mqtt_publish(topic, payload, 1) == 0) {
        char buffer[256];
        snprintf(buffer, sizeof(buffer), "Successfully published to '%s'.", topic);
        return strdup(buffer);
    } else {
        return strdup("Error: Failed to publish message. Check MQTT connection.");
    }
}
