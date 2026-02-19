#include <stdlib.h>
#include <stdio.h>
#include "utils/cJSON.h" 
#include "tools.h" // 引入基础工具定义

// 使用 DEFINE_TOOL 宏定义工具函数
// 自动生成函数签名: char* tool_my_add(cJSON* args)
DEFINE_TOOL(my_add) {
    // 1. 解析参数 (假设 args 是 [1, 2])
    // GET_ARG_INT(index, variable_name)
    GET_ARG_INT(0, num1); 
    GET_ARG_INT(1, num2);   

    // 2. 执行逻辑
    // ...

    // 3. 返回结果 (自动处理内存分配)
    char buffer[128];
    snprintf(buffer, sizeof(buffer), "%d + %d = %d", num1, num2, num1 + num2);  
    
    RETURN_STRING(buffer);
}