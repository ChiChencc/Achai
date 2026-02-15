#include <stdio.h>
#include <unistd.h>
#include <string.h>
#include "network/mqtt_client.h"
#include "utils/logger.h"

// Callback function to handle incoming messages
void on_message(const char* topic, const char* payload, int payloadlen) {
    char buf[1024];
    int len = payloadlen < (int)sizeof(buf) - 1 ? payloadlen : (int)sizeof(buf) - 1;
    strncpy(buf, payload, len);
    buf[len] = '\0';
    
    printf("\n[TEST] Received Message:\n");
    printf("  Topic: %s\n", topic);
    printf("  Payload: %s\n", buf);
}

int main() {
    // Initialize logger
    logger_init();
    
    printf("=== ACHAI MQTT Test ===\n");
    
    // 1. Initialize
    if (mqtt_init() != 0) {
        fprintf(stderr, "Failed to init MQTT.\n");
        return 1;
    }
    
    // Set callback
    mqtt_set_callback(on_message);
    
    // 2. Connect
    if (mqtt_connect_broker() != 0) {
        fprintf(stderr, "Failed to connect to broker.\n");
        return 1;
    }
    
    // 3. Subscribe
    const char* topic = "achai/test";
    if (mqtt_subscribe(topic, 1) != 0) {
        fprintf(stderr, "Failed to subscribe.\n");
        return 1;
    }
    
    // 4. Loop: Publish messages
    int count = 0;
    while (count < 5) {
        char msg[64];
        snprintf(msg, sizeof(msg), "Hello MQTT %d from Achai Test", count++);
        
        printf("[TEST] Publishing: %s\n", msg);
        mqtt_publish(topic, msg, 1);
        
        sleep(1);
    }
    
    // 5. Cleanup
    mqtt_disconnect();
    printf("=== Test Finished ===\n");
    
    return 0;
}
