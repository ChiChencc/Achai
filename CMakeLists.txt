cmake_minimum_required(VERSION 3.10)
project(ACHAI VERSION 2.2 LANGUAGES C)

# 设置 C 标准
set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED True)

# 编译选项
add_compile_options(-Wall -Wextra -O2)

# --- Third Party: Paho MQTT C ---
# 配置 Paho MQTT 选项：只编译静态库，不编译测试和文档，不使用 SSL (视需求而定，这里先禁用简化依赖)
set(PAHO_BUILD_STATIC TRUE CACHE BOOL "Build static library" FORCE)
set(PAHO_BUILD_SHARED FALSE CACHE BOOL "Build shared library" FORCE)
set(PAHO_BUILD_DOCUMENTATION FALSE CACHE BOOL "Build documentation" FORCE)
set(PAHO_BUILD_SAMPLES FALSE CACHE BOOL "Build sample programs" FORCE)
set(PAHO_WITH_SSL FALSE CACHE BOOL "Build with SSL support" FORCE)
set(PAHO_BUILD_TESTS FALSE CACHE BOOL "Build tests" FORCE) # 尝试禁用测试

# 添加子目录
add_subdirectory(third_party/paho.mqtt.c)

# --- Source Files ---
# 查找所有源文件 (排除 test_mqtt.c，避免多重 main 定义)
file(GLOB_RECURSE SRC_FILES
    "src/*.c"
    "src/*.h"
)
# 从 SRC_FILES 中移除 src/test_mqtt.c
list(REMOVE_ITEM SRC_FILES "${CMAKE_SOURCE_DIR}/src/test_mqtt.c")

# 包含头文件路径
include_directories(src)
# 包含 Paho MQTT 头文件 (通常在 src 目录下)
include_directories(third_party/paho.mqtt.c/src)

# 添加主程序可执行文件
add_executable(Achai ${SRC_FILES})
target_link_libraries(Achai PRIVATE m paho-mqtt3c-static pthread)

# 添加 MQTT 测试程序
add_executable(test_mqtt 
    src/test_mqtt.c 
    src/network/mqtt_client.c 
    src/core/ipc.c
    src/utils/logger.c 
    src/utils/cJSON.c
)
target_link_libraries(test_mqtt PRIVATE m paho-mqtt3c-static pthread)

# 打印构建信息
message(STATUS "Build type: ${CMAKE_BUILD_TYPE}")
message(STATUS "Compiler: ${CMAKE_C_COMPILER}")
message(STATUS "Source files found: ${SRC_FILES}")
