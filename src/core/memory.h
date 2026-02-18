#ifndef MEMORY_H
#define MEMORY_H

#include <stdbool.h>

// 简单的消息结构体，用于归档
typedef struct {
    char* role;
    char* content;
} MemoryMessage;

// 初始化 Memory 模块 (连接 DB, 初始化 Embedding)
// db_path: 数据库路径 (默认 "achai.db")
// embedding_model_path: Embedding 模型路径
int memory_init(const char* db_path, const char* embedding_model_path);

// 关闭 Memory 模块
void memory_cleanup();

// 归档对话历史
// messages: 对话消息数组
// count: 消息数量
// 返回: 0 成功, -1 失败
int memory_archive_chat(const MemoryMessage* messages, int count);

// 搜索历史记忆
// query: 搜索关键词
// limit: 返回结果数量限制
// 返回: JSON 格式的搜索结果字符串 (需调用者 free)
// 格式: [{"content": "...", "distance": 0.123}, ...]
char* memory_search_history(const char* query, int limit);

// 获取 KV 记忆 (精确匹配)
// 返回: Value 字符串 (需调用者 free) 或 NULL
char* memory_get_kv(const char* key);

// 搜索 KV 记忆 (模糊匹配 Key 或 Value)
// 返回: JSON 对象字符串 {"key1": "val1", ...} (需调用者 free)
char* memory_search_kv(const char* pattern);

// --- JSON History Management ---

// 加载最近的聊天记录 (从 JSON 文件)
// limit: 加载条数 (通常为 5)
// count_out: 输出实际加载的消息数量
// 返回: MemoryMessage 数组 (需调用者 free, 且释放内部字符串)
MemoryMessage* memory_load_recent_chat(int limit, int* count_out);

// 追加一条消息到 JSON 文件
// role: "user" or "AI"
// content: 消息内容
void memory_append_chat(const char* role, const char* content);

// 检查并归档 (如果历史记录超过阈值)
// threshold: 触发归档的条数 (e.g. 25)
// keep: 归档后保留的条数 (e.g. 5)
// overlap: 归档时重叠保留的条数 (e.g. 5, 即归档25条但只删20条，其中5条重叠)
// 返回: 1 表示触发了归档，0 表示未触发
int memory_check_and_archive(int threshold, int keep, int overlap);

#endif // MEMORY_H
