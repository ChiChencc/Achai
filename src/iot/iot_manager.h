#ifndef IOT_MANAGER_H
#define IOT_MANAGER_H

#include <stddef.h>
#include "iot_common.h"

// Initialize IoT subsystem
int iot_init(void);

// Process incoming MQTT message
// Returns 1 if handled (is an IoT message), 0 otherwise
int iot_process_message(const char* topic, const char* payload);

// Validate and normalize a value string for a specific device type
// Returns 0 on success, -1 on validation error
int iot_normalize_value(const IoTDevice* dev, const char* raw_value, char* out_buffer, size_t out_size);

// Subscribe to all readable IoT topics
// Should be called after MQTT connection is established
void iot_subscribe_all(void);

// Shutdown
void iot_cleanup(void);

#endif // IOT_MANAGER_H
