#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <time.h>
#include "MQTTClient.h"
#include "mqtt_client.h"
#include "../utils/logger.h"
#include "../core/ipc.h" // 引入 IPC

// 默认配置
#define DEFAULT_MQTT_HOST "localhost"
#define DEFAULT_MQTT_PORT "1883"
#define DEFAULT_CLIENT_ID "achai_client"

static MQTTClient g_client;
static bool g_connected = false;
static time_t g_last_reconnect_time = 0;
// static mqtt_message_callback_t g_callback = NULL; // 不再使用简单的回调

// 配置存储
static char* g_host = NULL;
static char* g_port = NULL;
static char* g_client_id = NULL;

// --- Callbacks ---

static void conn_lost(void *context, char *cause) {
    (void)context;
    g_connected = false;
    LOG_E("[MQTT] Connection lost: %s", cause);
}

static int msg_arrived(void *context, char *topicName, int topicLen, MQTTClient_message *message) {
    (void)context;
    (void)topicLen;
    // 记录完整接收日志 (Debug Level)
    LOG_D("[MQTT RX] Topic: %s, Payload: %.*s", topicName, message->payloadlen, (char*)message->payload);

    // 收到消息，转发给 IPC 管道
    if (message->payloadlen > 0) {
        IPCMessage msg;
        msg.type = IPC_MSG_MQTT_TEXT;
        
        // 复制 Topic
        strncpy(msg.source, topicName, sizeof(msg.source) - 1);
        msg.source[sizeof(msg.source) - 1] = '\0';
        
        // 复制 Content
        int len = message->payloadlen < (int)sizeof(msg.content) - 1 ? message->payloadlen : (int)sizeof(msg.content) - 1;
        memcpy(msg.content, message->payload, len);
        msg.content[len] = '\0';
        
        // 发送给主线程
        ipc_send_msg(&msg);
    }
    
    MQTTClient_freeMessage(&message);
    MQTTClient_free(topicName);
    return 1;
}

static void delivery_complete(void *context, MQTTClient_deliveryToken dt) {
    (void)context;
    (void)dt;
    // LOG_D("[MQTT] Delivery complete for token %d", dt);
}

// --- Implementation ---

int mqtt_init(void) {
    // 读取配置
    const char* env_host = getenv("MQTT_HOST");
    const char* env_port = getenv("MQTT_PORT");
    const char* env_id = getenv("MQTT_CLIENT_ID");

    g_host = strdup(env_host ? env_host : DEFAULT_MQTT_HOST);
    g_port = strdup(env_port ? env_port : DEFAULT_MQTT_PORT);
    g_client_id = strdup(env_id ? env_id : DEFAULT_CLIENT_ID);

    char url[256];
    snprintf(url, sizeof(url), "tcp://%s:%s", g_host, g_port);

    LOG_I("[MQTT] Initializing client for %s (ID: %s)", url, g_client_id);

    int rc = MQTTClient_create(&g_client, url, g_client_id,
        MQTTCLIENT_PERSISTENCE_NONE, NULL);
    
    if (rc != MQTTCLIENT_SUCCESS) {
        LOG_E("[MQTT] Failed to create client, return code %d", rc);
        return -1;
    }

    // 设置回调
    rc = MQTTClient_setCallbacks(g_client, NULL, conn_lost, msg_arrived, delivery_complete);
    if (rc != MQTTCLIENT_SUCCESS) {
        LOG_E("[MQTT] Failed to set callbacks, return code %d", rc);
        return -1;
    }

    return 0;
}

int mqtt_connect_broker(void) {
    if (g_connected) return 0;

    MQTTClient_connectOptions conn_opts = MQTTClient_connectOptions_initializer;
    conn_opts.keepAliveInterval = 20;
    conn_opts.cleansession = 1;
    
    // 如果需要鉴权
    const char* user = getenv("MQTT_USERNAME");
    const char* pass = getenv("MQTT_PASSWORD");
    if (user) conn_opts.username = user;
    if (pass) conn_opts.password = pass;

    LOG_I("[MQTT] Connecting to broker...");
    int rc = MQTTClient_connect(g_client, &conn_opts);
    
    if (rc != MQTTCLIENT_SUCCESS) {
        LOG_E("[MQTT] Failed to connect, return code %d", rc);
        return -1;
    }

    g_connected = true;
    LOG_I("[MQTT] Connected successfully.");
    return 0;
}

void mqtt_disconnect(void) {
    if (g_connected) {
        MQTTClient_disconnect(g_client, 10000);
        g_connected = false;
    }
    MQTTClient_destroy(&g_client);
    
    if (g_host) free(g_host);
    if (g_port) free(g_port);
    if (g_client_id) free(g_client_id);
}

int mqtt_publish(const char* topic, const char* payload, int qos) {
    if (!g_connected) return -1;

    // 记录完整发送日志 (Debug Level)
    LOG_D("[MQTT TX] Topic: %s, Payload: %s", topic, payload);

    MQTTClient_message pubmsg = MQTTClient_message_initializer;
    pubmsg.payload = (void*)payload;
    pubmsg.payloadlen = (int)strlen(payload);
    pubmsg.qos = qos;
    pubmsg.retained = 0;
    
    MQTTClient_deliveryToken token;
    int rc = MQTTClient_publishMessage(g_client, topic, &pubmsg, &token);
    
    if (rc != MQTTCLIENT_SUCCESS) {
        LOG_E("[MQTT] Failed to publish message, return code %d", rc);
        return -1;
    }

    // 同步等待完成? 还是异步?
    // rc = MQTTClient_waitForCompletion(g_client, token, 1000L);
    // LOG_D("[MQTT] Message with delivery token %d delivered", token);
    
    return 0;
}

int mqtt_subscribe(const char* topic, int qos) {
    if (!g_connected) return -1;

    LOG_I("[MQTT] Subscribing to topic: %s", topic);
    int rc = MQTTClient_subscribe(g_client, topic, qos);
    
    if (rc != MQTTCLIENT_SUCCESS) {
        LOG_E("[MQTT] Failed to subscribe, return code %d", rc);
        return -1;
    }
    
    return 0;
}

void mqtt_set_callback(mqtt_message_callback_t cb) {
    // g_callback = cb;
    (void)cb;
}

bool mqtt_is_connected(void) {
    return g_connected;
}

int mqtt_check_reconnect(void) {
    if (g_connected) return 0;
    
    time_t now = time(NULL);
    // 重连间隔：5秒
    if (now - g_last_reconnect_time < 5) {
        return 0;
    }
    
    g_last_reconnect_time = now;
    LOG_I("[MQTT] Connection lost. Attempting to reconnect...");
    
    // 如果已经初始化过，可以直接 connect
    // 注意：mqtt_connect_broker() 内部会检查 g_connected
    
    if (mqtt_connect_broker() == 0) {
        LOG_I("[MQTT] Reconnected successfully.");
        return 1;
    } else {
        LOG_E("[MQTT] Reconnection failed.");
        return 0;
    }
}

