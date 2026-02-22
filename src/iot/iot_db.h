#ifndef IOT_DB_H
#define IOT_DB_H

#include "iot_common.h"

// Initialize IoT database
int iot_db_init(const char* db_path);

// Update device state
int iot_db_update(const IoTDevice* device, const char* value);

// Get device state (populates value and last_update in device struct)
int iot_db_get(IoTDevice* device);

// Close database
void iot_db_close(void);

#endif // IOT_DB_H
