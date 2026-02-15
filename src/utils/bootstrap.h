#ifndef BOOTSTRAP_H
#define BOOTSTRAP_H

/**
 * @brief 初始化应用程序的运行环境
 * 
 * 1. 检查关键目录是否存在 (ACHAI_WORKSPACE, ACHAI_SKILLS_DIR)
 * 2. 如果不存在，自动创建
 * 3. 如果环境变量未设置，设置默认值
 * 
 * @return int 成功返回 0，失败返回 -1
 */
int bootstrap_init(void);

#endif // BOOTSTRAP_H
