cmake_minimum_required(VERSION 3.10)

# Project Definition
project(ACHAI VERSION 2.2 LANGUAGES C CXX)

# C Standard
set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED True)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED True)

# --- Compiler Options & Security Flags (Global) ---
# Apply these flags to ALL targets (including dependencies like Paho MQTT)
if(CMAKE_BUILD_TYPE STREQUAL "Debug")
    message(STATUS "Debug build detected: Enabling AddressSanitizer and Security Flags")
    add_compile_options(
        -O0 -g                      # Disable optimization for better debugging
        -fsanitize=address          # AddressSanitizer (ASan)
        -fsanitize=undefined        # UndefinedBehaviorSanitizer (UBSan)
        -fno-omit-frame-pointer     # Better stack traces
        -fstack-protector-strong    # Stack smashing protection
    )
else()
    message(STATUS "Release build detected: Enabling optimizations")
    add_compile_options(-O2)
    add_definitions(-D_FORTIFY_SOURCE=2)
endif()

# --- Third Party: llama.cpp ---
set(LLAMA_BUILD_EXAMPLES OFF CACHE BOOL "Build llama.cpp examples" FORCE)
set(LLAMA_BUILD_TESTS OFF CACHE BOOL "Build llama.cpp tests" FORCE)
set(LLAMA_BUILD_SERVER OFF CACHE BOOL "Build llama.cpp server" FORCE)
add_subdirectory(third_party/llama.cpp)

# --- Third Party: Paho MQTT C ---
# Configure Paho MQTT to build static library only
set(PAHO_BUILD_STATIC TRUE CACHE BOOL "Build static library" FORCE)
set(PAHO_BUILD_SHARED FALSE CACHE BOOL "Build shared library" FORCE)
set(PAHO_BUILD_DOCUMENTATION FALSE CACHE BOOL "Build documentation" FORCE)
set(PAHO_BUILD_SAMPLES FALSE CACHE BOOL "Build sample programs" FORCE)
set(PAHO_WITH_SSL TRUE CACHE BOOL "Build with SSL support" FORCE)
set(PAHO_ENABLE_TESTING FALSE CACHE BOOL "Build tests" FORCE)

# 重要: 解决 Paho MQTT 与 OpenSSL 之间的符号冲突 (SHA1_Init/Update/Final)
# 通过定义 OPENSSL 宏，告诉 Paho 使用 OpenSSL 的实现而不是自带的
add_definitions(-DOPENSSL)

# 确保 Paho MQTT 能找到 OpenSSL 的头文件
if(CMAKE_CROSSCOMPILING)
    # 交叉编译时，使用我们通过 arm_toolchain.cmake 指定的 OpenSSL 路径
    include_directories(${OPENSSL_INCLUDE_DIR})
else()
    # 本地编译时，使用系统 OpenSSL
    # 通常 find_package(OpenSSL) 会设置 OPENSSL_INCLUDE_DIR
    include_directories(${OPENSSL_INCLUDE_DIR})
endif()

add_subdirectory(third_party/paho.mqtt.c)

# --- Dependencies ---
if(CMAKE_CROSSCOMPILING)
    # 当链接静态 libcurl 时，我们需要手动链接其依赖项 (OpenSSL, ZLib)
    find_package(CURL REQUIRED)
    find_package(OpenSSL REQUIRED)
    find_package(ZLIB REQUIRED)
else()
    # 本地编译通常使用动态库，不需要显式链接依赖项
    # 但为了兼容性，我们还是加上它们，因为这不会有害
    find_package(CURL REQUIRED)
    find_package(OpenSSL REQUIRED)
    find_package(ZLIB REQUIRED)
endif()

# --- Source Files ---
# Find all source files in src/ and tools/
file(GLOB_RECURSE SRC_FILES "src/*.c" "src/*.cpp")

# Exclude test files from main executable to avoid multiple 'main' definitions
list(REMOVE_ITEM SRC_FILES "${CMAKE_SOURCE_DIR}/src/test_mqtt.c")

# Suppress warnings for sqlite3 and sqlite-vec
set_source_files_properties(src/utils/sqlite3.c PROPERTIES COMPILE_FLAGS "-w")
set_source_files_properties(src/utils/mempool.c PROPERTIES COMPILE_FLAGS "-Wall -Wextra")
set_source_files_properties(src/utils/strpool.c PROPERTIES COMPILE_FLAGS "-Wall -Wextra")

# 自动检测目标架构并启用对应的 SIMD 加速
if(CMAKE_SYSTEM_PROCESSOR MATCHES "aarch64|arm64")
    message(STATUS "sqlite-vec: Enabling NEON optimization for ARM")
    # 启用 ARM NEON 加速，并允许宽松的向量类型转换 (-flax-vector-conversions)
    # 以解决 sqlite-vec.c 中 int8x16_t 到 uint8x16_t 的隐式转换问题
    set_source_files_properties(src/utils/sqlite-vec.c 
        PROPERTIES COMPILE_FLAGS "-w -DSQLITE_CORE -DSQLITE_VEC_ENABLE_NEON -flax-vector-conversions"
    )
    # 强制整个 target 使用宽松向量转换 (为了确保万无一失)
    add_compile_options(-flax-vector-conversions)
elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|amd64")
    message(STATUS "sqlite-vec: Enabling AVX optimization for x86")
    # 启用 x86 AVX 加速
    set_source_files_properties(src/utils/sqlite-vec.c 
        PROPERTIES COMPILE_FLAGS "-w -DSQLITE_CORE -DSQLITE_VEC_ENABLE_AVX -mavx"
    )
else()
    # 默认回退（无加速）
    set_source_files_properties(src/utils/sqlite-vec.c 
        PROPERTIES COMPILE_FLAGS "-w -DSQLITE_CORE"
    )
endif()

set_source_files_properties(src/core/memory.c PROPERTIES COMPILE_FLAGS "-DSQLITE_CORE")

# --- Main Executable: Achai ---
add_executable(Achai ${SRC_FILES})
set_target_properties(Achai PROPERTIES LINKER_LANGUAGE CXX)

# Include Directories
target_include_directories(Achai PRIVATE
    src
    src/tools
    ${CURL_INCLUDE_DIRS}
    third_party/paho.mqtt.c/src
    third_party/llama.cpp/include
    third_party/llama.cpp/ggml/include
)

# Compile Options (Strict warnings for OUR code only)
target_compile_options(Achai PRIVATE -Wall -Wextra)

# Link Libraries
if(CMAKE_CROSSCOMPILING)
    # 交叉编译时，使用静态链接
    target_link_libraries(Achai PRIVATE
        m
        paho-mqtt3cs-static
        pthread
        ${CURL_LIBRARIES}
        OpenSSL::SSL
        OpenSSL::Crypto
        ZLIB::ZLIB
        llama
        ggml
        dl
    )
else()
    # 本地编译时，Paho 依然使用静态库 (因为它在 third_party 下)
    # 但系统库 (curl, ssl, zlib) 应该使用动态链接
    target_link_libraries(Achai PRIVATE
        m
        paho-mqtt3cs-static
        pthread
        ${CURL_LIBRARIES}
        OpenSSL::SSL
        OpenSSL::Crypto
        ZLIB::ZLIB
        llama
        ggml
        dl
    )
endif()

# 临时修复: 禁用 OpenSSL 3.0 中被废弃的 DES 函数 (libcurl NTLM 需要)
target_compile_definitions(Achai PRIVATE OPENSSL_SUPPRESS_DEPRECATED)

# Add Sanitizer Link Flags for Debug Build
if(CMAKE_BUILD_TYPE STREQUAL "Debug")
    target_link_libraries(Achai PRIVATE -fsanitize=address -fsanitize=undefined)
endif()

# --- Testing ---
# 交叉编译时，默认禁用测试，因为我们无法在宿主机运行 ARM 二进制
# 且测试代码也需要链接这些复杂的静态库，容易引发更多链接问题
option(ACHAI_BUILD_TESTS "Build tests" OFF)
if(ACHAI_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

# --- Build Info ---
message(STATUS "Build type: ${CMAKE_BUILD_TYPE}")
message(STATUS "Compiler: ${CMAKE_C_COMPILER}")
