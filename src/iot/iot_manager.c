#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "iot_manager.h"
#include "iot_config.h"
#include "iot_db.h"
#include "../network/mqtt_client.h"
#include "../utils/logger.h"

#define DEFAULT_CONFIG_FILENAME "iot_config.json"
#define DEFAULT_DB_PATH "iot.db"

int iot_init(void) {
    LOG_I("[IoT] Initializing IoT Manager...");

    // 1. Load Config
    const char* env_config_path = getenv("ACHAI_IOT_CONFIG");
    char config_path[512];
    FILE *f = NULL;
    
    // 0. Try Environment Variable first
    if (env_config_path) {
        snprintf(config_path, sizeof(config_path), "%s", env_config_path);
        f = fopen(config_path, "r");
        if (f) {
            LOG_I("[IoT] Loading config from env ACHAI_IOT_CONFIG: %s", config_path);
            fclose(f);
        } else {
            LOG_W("[IoT] Warning: ACHAI_IOT_CONFIG set to '%s' but file not found.", config_path);
        }
    }
    
    // 1. Try current directory
    if (!f) {
        snprintf(config_path, sizeof(config_path), "%s", DEFAULT_CONFIG_FILENAME);
        f = fopen(config_path, "r");
        if (f) { fclose(f); }
    }
    
    // 2. Try config/ subdirectory
    if (!f) {
        snprintf(config_path, sizeof(config_path), "config/%s", DEFAULT_CONFIG_FILENAME);
        f = fopen(config_path, "r");
        if (f) { fclose(f); }
    }

    // 3. Try parent directory config/ (useful if running from build/)
    if (!f) {
        snprintf(config_path, sizeof(config_path), "../config/%s", DEFAULT_CONFIG_FILENAME);
        f = fopen(config_path, "r");
        if (f) { fclose(f); }
    }
    
    if (!f) {
         LOG_W("[IoT] No iot_config.json found. IoT features disabled.");
         return -1;
    }

    if (iot_config_load(config_path) != 0) {
        LOG_W("[IoT] Failed to load config from %s. IoT features disabled.", config_path);
        return -1;
    }

    // 2. Init DB
    const char* db_env = getenv("ACHAI_IOT_DB");
    char db_path[1024];

    if (db_env) {
        strncpy(db_path, db_env, sizeof(db_path) - 1);
        db_path[sizeof(db_path) - 1] = '\0';
    } else {
        // Use ACHAI_IOT_DIR if available (set by bootstrap)
        const char* iot_dir = getenv("ACHAI_IOT_DIR");
        if (iot_dir) {
            snprintf(db_path, sizeof(db_path), "%s/%s", iot_dir, DEFAULT_DB_PATH);
        } else {
             // Fallback to local file
             strncpy(db_path, DEFAULT_DB_PATH, sizeof(db_path) - 1);
             db_path[sizeof(db_path) - 1] = '\0';
        }
    }

    if (iot_db_init(db_path) != 0) {
        LOG_E("[IoT] Failed to init database at %s", db_path);
        return -1;
    }

    // 3. Subscribe to topics
    int count = 0;
    const IoTDevice* devices = iot_config_get_all_devices(&count);
    
    printf("[IoT] Loaded %d devices from config:\n", count);
    for (int i = 0; i < count; i++) {
        printf("  - %s (Topic: %s, Access: %s)\n", devices[i].name, devices[i].topic, 
            devices[i].access == IOT_ACCESS_READ ? "Read" : "Write");
    }
    
    if (mqtt_is_connected()) {
        iot_subscribe_all();
    } else {
        LOG_W("[IoT] MQTT not connected. Subscriptions will be handled on reconnect.");
    }

    return 0;
}

void iot_subscribe_all(void) {
    int count = 0;
    const IoTDevice* devices = iot_config_get_all_devices(&count);
    
    if (!mqtt_is_connected()) return;

    for (int i = 0; i < count; i++) {
        if (devices[i].access == IOT_ACCESS_READ) {
            mqtt_subscribe(devices[i].topic, 1);
            LOG_I("[IoT] Subscribed to %s (%s)", devices[i].topic, devices[i].name);
        }
    }
}

#include <ctype.h>

// Helper to check if string represents true/1/on/locked/open
static int is_truthy(const char* val) {
    if (strcasecmp(val, "true") == 0) return 1;
    if (strcasecmp(val, "on") == 0) return 1;
    if (strcasecmp(val, "1") == 0) return 1;
    if (strcasecmp(val, "locked") == 0) return 1;
    if (strcasecmp(val, "open") == 0) return 1;
    if (strcasecmp(val, "yes") == 0) return 1;
    return 0;
}

// Helper to check if string represents false/0/off/unlocked/closed
static int is_falsy(const char* val) {
    if (strcasecmp(val, "false") == 0) return 1;
    if (strcasecmp(val, "off") == 0) return 1;
    if (strcasecmp(val, "0") == 0) return 1;
    if (strcasecmp(val, "unlocked") == 0) return 1;
    if (strcasecmp(val, "closed") == 0) return 1;
    if (strcasecmp(val, "no") == 0) return 1;
    return 0;
}

// Normalize payload based on device type
// Returns 0 on success, -1 on validation error
int iot_normalize_value(const IoTDevice* dev, const char* raw_payload, char* out_buffer, size_t out_size) {
    if (!raw_payload || !out_buffer) return -1;
    
    // Trim whitespace
    while (isspace((unsigned char)*raw_payload)) raw_payload++;
    char temp[256];
    strncpy(temp, raw_payload, sizeof(temp) - 1);
    temp[sizeof(temp) - 1] = '\0';
    // Trim trailing
    char* end = temp + strlen(temp) - 1;
    while(end > temp && isspace((unsigned char)*end)) end--;
    end[1] = '\0';

    if (dev->type == IOT_TYPE_BOOL) {
        if (is_truthy(temp)) {
            strncpy(out_buffer, "true", out_size - 1);
            return 0;
        }
        if (is_falsy(temp)) {
            strncpy(out_buffer, "false", out_size - 1);
            return 0;
        }
        // Unknown boolean value
        return -1;
    }
    else if (dev->type == IOT_TYPE_INT) {
        char* endptr;
        long val = strtol(temp, &endptr, 10);
        if (endptr == temp || *endptr != '\0') return -1; // Not a valid integer
        snprintf(out_buffer, out_size, "%ld", val);
        return 0;
    }
    else if (dev->type == IOT_TYPE_FLOAT) {
        char* endptr;
        double val = strtod(temp, &endptr);
        if (endptr == temp || *endptr != '\0') return -1; // Not a valid float
        snprintf(out_buffer, out_size, "%g", val); // %g removes trailing zeros
        return 0;
    }
    
    // For strings, just copy (maybe truncate if too long)
    strncpy(out_buffer, temp, out_size - 1);
    out_buffer[out_size - 1] = '\0';
    return 0;
}

int iot_process_message(const char* topic, const char* payload) {
    const IoTDevice* dev = iot_config_get_device_by_topic(topic);
    if (!dev) {
        return 0; // Not an IoT topic
    }

    // Only devices with READ access are stored in the database (status updates)
    if (dev->access != IOT_ACCESS_READ) {
        return 1; // Handled (known topic) but ignored for DB storage
    }

    char normalized_value[256] = {0};
    if (iot_normalize_value(dev, payload, normalized_value, sizeof(normalized_value)) != 0) {
        LOG_W("[IoT] Invalid payload for %s (%s): '%s'. Update skipped.", dev->name, dev->topic, payload);
        return 1; // Handled but rejected
    }

    // Update DB with normalized value
    if (iot_db_update(dev, normalized_value) == 0) {
        LOG_D("[IoT] Updated %s (%s) = %s (raw: %s)", dev->name, dev->topic, normalized_value, payload);
    } else {
        LOG_E("[IoT] Failed to update %s", dev->name);
    }

    return 1; // Handled
}

void iot_cleanup(void) {
    iot_db_close();
}
