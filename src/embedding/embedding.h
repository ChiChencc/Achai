#ifndef EMBEDDING_H
#define EMBEDDING_H

#ifdef __cplusplus
extern "C" {
#endif

// 初始化 Embedding 模型
// model_path: 模型路径 (如果为 NULL，则使用默认)
int embedding_init(const char* model_path);

// 释放资源
void embedding_cleanup();

// 获取文本的 Embedding
// text: 输入文本
// embedding: 输出向量缓冲区 (调用者分配)
// dim: 缓冲区大小 (必须匹配模型维度，通常 768 或 1024)
// 返回: 0 成功, -1 失败
int embedding_get(const char* text, float* embedding, int dim);

// 获取模型维度
int embedding_get_dim();

#ifdef __cplusplus
}
#endif

#endif // EMBEDDING_H
