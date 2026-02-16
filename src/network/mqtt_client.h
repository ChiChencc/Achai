#ifndef MQTT_CLIENT_H
#define MQTT_CLIENT_H

#include <stdbool.h>

/**
 * @brief MQTT 消息回调函数类型
 * 
 * @param topic 消息的主题
 * @param payload 消息内容
 * @param payloadlen 内容长度
 */
typedef void (*mqtt_message_callback_t)(const char* topic, const char* payload, int payloadlen);

/**
 * @brief 初始化 MQTT 客户端
 * 
 * 从环境变量读取配置:
 * - MQTT_HOST (default: "localhost")
 * - MQTT_PORT (default: "1883")
 * - MQTT_CLIENT_ID (default: "achai_client")
 * 
 * @return int 0 成功, -1 失败
 */
int mqtt_init(void);

/**
 * @brief 连接到 MQTT Broker
 * 
 * 这是一个阻塞调用，直到连接成功或失败。
 * 内部会自动启动一个后台线程处理消息循环。
 * 
 * @return int 0 成功, -1 失败
 */
int mqtt_connect_broker(void);

/**
 * @brief 断开连接并清理资源
 */
void mqtt_disconnect(void);

/**
 * @brief 发布消息
 * 
 * @param topic 主题
 * @param payload 消息内容
 * @param qos 服务质量 (0, 1, 2)
 * @return int 0 成功, -1 失败
 */
int mqtt_publish(const char* topic, const char* payload, int qos);

/**
 * @brief 订阅主题
 * 
 * @param topic 主题 (支持通配符 + #)
 * @param qos 服务质量
 * @return int 0 成功, -1 失败
 */
int mqtt_subscribe(const char* topic, int qos);

/**
 * @brief 设置全局消息回调
 * 
 * 当收到任何订阅消息时调用。
 * 后续可以扩展为针对不同 Topic 注册不同回调。
 */
void mqtt_set_callback(mqtt_message_callback_t cb);

/**
 * @brief 检查是否已连接
 */
bool mqtt_is_connected(void);

/**
 * @brief 检查连接状态并尝试重连
 * 
 * 如果连接断开且距离上次重连超过一定时间（如 5 秒），则尝试重连。
 * 
 * @return int 1: 重连成功; 0: 无需重连或重连失败
 */
int mqtt_check_reconnect(void);

#endif // MQTT_CLIENT_H
