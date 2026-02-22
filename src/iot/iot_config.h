#ifndef IOT_CONFIG_H
#define IOT_CONFIG_H

#include "iot_common.h"

// Load IoT configuration from the specified JSON file path
int iot_config_load(const char* config_path);

// Get device configuration by topic
// Returns pointer to internal static storage or NULL if not found
const IoTDevice* iot_config_get_device_by_topic(const char* topic);

// Get device configuration by name
const IoTDevice* iot_config_get_device_by_name(const char* name);

// Get all devices
const IoTDevice* iot_config_get_all_devices(int* count);

// Reload configuration
int iot_config_reload(void);

#endif // IOT_CONFIG_H
