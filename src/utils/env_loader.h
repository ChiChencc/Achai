#ifndef ENV_LOADER_H
#define ENV_LOADER_H

/**
 * @brief 从 .env 文件加载环境变量
 * 
 * 会尝试加载当前目录下的 .env，如果没有找到，会尝试加载父目录的 .env。
 * 使用 setenv() 将读取到的键值对注入进程环境。
 * 如果环境变量已存在，不会覆盖（overwrite=0）。
 * 
 * @return int 成功返回 0，失败返回 -1
 */
int load_dotenv(void);

#endif // ENV_LOADER_H
