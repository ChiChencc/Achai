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
set(PAHO_WITH_SSL FALSE CACHE BOOL "Build with SSL support" FORCE)
set(PAHO_ENABLE_TESTING FALSE CACHE BOOL "Build tests" FORCE)

add_subdirectory(third_party/paho.mqtt.c)

# --- Dependencies ---
find_package(CURL REQUIRED)

# --- Source Files ---
# Find all source files in src/
file(GLOB_RECURSE SRC_FILES "src/*.c" "src/*.cpp")

# Exclude test files from main executable to avoid multiple 'main' definitions
list(REMOVE_ITEM SRC_FILES "${CMAKE_SOURCE_DIR}/src/test_mqtt.c")

# Suppress warnings for sqlite3 and sqlite-vec
set_source_files_properties(src/utils/sqlite3.c PROPERTIES COMPILE_FLAGS "-w")
set_source_files_properties(src/utils/sqlite-vec.c PROPERTIES COMPILE_FLAGS "-w -DSQLITE_CORE")
set_source_files_properties(src/core/memory.c PROPERTIES COMPILE_FLAGS "-DSQLITE_CORE")

# --- Main Executable: Achai ---
add_executable(Achai ${SRC_FILES})
set_target_properties(Achai PROPERTIES LINKER_LANGUAGE CXX)

# Include Directories
target_include_directories(Achai PRIVATE
    src
    ${CURL_INCLUDE_DIRS}
    third_party/paho.mqtt.c/src
    third_party/llama.cpp/include
    third_party/llama.cpp/ggml/include
)

# Compile Options (Strict warnings for OUR code only)
target_compile_options(Achai PRIVATE -Wall -Wextra)

# Link Libraries
target_link_libraries(Achai PRIVATE
    m
    paho-mqtt3c-static
    pthread
    ${CURL_LIBRARIES}
    llama
    dl
)

# Add Sanitizer Link Flags for Debug Build
if(CMAKE_BUILD_TYPE STREQUAL "Debug")
    target_link_libraries(Achai PRIVATE -fsanitize=address -fsanitize=undefined)
endif()

# --- Test Executable: test_mqtt ---
add_executable(test_mqtt 
    src/test_mqtt.c 
    src/network/mqtt_client.c 
    src/core/ipc.c
    src/utils/logger.c 
    src/utils/cJSON.c
)

target_include_directories(test_mqtt PRIVATE
    src
    third_party/paho.mqtt.c/src
)

# Strict warnings for test code
target_compile_options(test_mqtt PRIVATE -Wall -Wextra)

target_link_libraries(test_mqtt PRIVATE
    m
    paho-mqtt3c-static
    pthread
)

# Add Sanitizer Link Flags for Debug Build
if(CMAKE_BUILD_TYPE STREQUAL "Debug")
    target_link_libraries(test_mqtt PRIVATE -fsanitize=address -fsanitize=undefined)
endif()

# --- Build Info ---
message(STATUS "Build type: ${CMAKE_BUILD_TYPE}")
message(STATUS "Compiler: ${CMAKE_C_COMPILER}")
