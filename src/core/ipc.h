#ifndef IPC_H
#define IPC_H

#include <stddef.h>

/**
 * @brief 消息类型
 */
typedef enum {
    IPC_MSG_MQTT_TEXT,   // 来自 MQTT 的纯文本消息
    IPC_MSG_MQTT_JSON,   // 来自 MQTT 的 JSON 消息 (预留)
    IPC_MSG_MCP_EVENT,   // 来自 MCP Server 的事件通知
    IPC_MSG_SYSTEM_EVENT // 系统内部事件 (预留)
} IPCMsgType;

/**
 * @brief IPC 消息结构体
 */
typedef struct {
    IPCMsgType type;
    char source[64];     // 来源标识 (如 topic 或 "system")
    char content[4096];  // 消息内容 (定长简单处理，避免频繁 malloc/free 跨线程风险)
} IPCMessage;

/**
 * @brief 初始化 IPC 管道
 * @return int 0 成功, -1 失败
 */
int ipc_init(void);

/**
 * @brief 获取管道读取端的文件描述符 (用于 select)
 */
int ipc_get_read_fd(void);

/**
 * @brief 发送消息到管道 (线程安全，原子写入)
 * @param msg 消息结构体指针
 * @return int 0 成功, -1 失败
 */
int ipc_send_msg(const IPCMessage* msg);

/**
 * @brief 从管道读取一条消息
 * @param msg 输出缓冲区
 * @return int 1 成功读取, 0 无数据, -1 错误
 */
int ipc_read_msg(IPCMessage* msg);

/**
 * @brief 清理资源
 */
void ipc_cleanup(void);

#endif // IPC_H
