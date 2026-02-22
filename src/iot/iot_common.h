#ifndef IOT_COMMON_H
#define IOT_COMMON_H

#include <time.h>

typedef enum {
    IOT_TYPE_UNKNOWN = 0,
    IOT_TYPE_INT,
    IOT_TYPE_FLOAT,
    IOT_TYPE_BOOL,
    IOT_TYPE_STRING
} IoTDataType;

typedef enum {
    IOT_ACCESS_READ = 0,
    IOT_ACCESS_WRITE
} IoTAccessMode;

typedef struct {
    char name[64];
    char topic[128]; // Primary topic
    IoTDataType type;
    IoTAccessMode access;
    char unit[32];
    char current_value[256];
    time_t last_update;
} IoTDevice;

#endif // IOT_COMMON_H
