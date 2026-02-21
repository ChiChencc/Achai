# Filter out src/main.c and mocked files from source files
set(TEST_SRC_FILES ${SRC_FILES})
list(REMOVE_ITEM TEST_SRC_FILES 
    "${CMAKE_SOURCE_DIR}/src/main.c"
    "${CMAKE_SOURCE_DIR}/src/network/llm_client.c"
    "${CMAKE_SOURCE_DIR}/src/network/model_driver/model_driver_volcengine.c"
    "${CMAKE_SOURCE_DIR}/src/embedding/embedding.cpp"
)

# Define unit test executable
add_executable(unit_tests
    unit/main_test.c
    unit/test_sds.c
    unit/test_cjson.c
    unit/test_logger.c
    unit/test_context.c
    unit/test_memory.c
    unit/test_agent.c
    unit/test_skills.c
    unit/test_tools.c
    unit/test_json_allocator.c
    unit/mocks.c
    ${TEST_SRC_FILES}
)

# Include directories
target_include_directories(unit_tests PRIVATE
    ${CMAKE_SOURCE_DIR}/src
    ${CMAKE_SOURCE_DIR}/src/tools
    ${CMAKE_SOURCE_DIR}/tools
    ${CMAKE_SOURCE_DIR}/tools/definitions
    ${CMAKE_SOURCE_DIR}/tests/framework
    ${CMAKE_SOURCE_DIR}/third_party/paho.mqtt.c/src
    ${CMAKE_SOURCE_DIR}/third_party/llama.cpp/include
    ${CMAKE_SOURCE_DIR}/third_party/llama.cpp/ggml/include
    ${CURL_INCLUDE_DIRS}
)

# Compile options
target_compile_options(unit_tests PRIVATE -Wall -Wextra)

# Source file properties for sqlite-vec and sqlite3 (duplicated from root CMakeLists.txt)
set(SQLITE_VEC_SRC "${CMAKE_SOURCE_DIR}/src/utils/sqlite-vec.c")
set(SQLITE3_SRC "${CMAKE_SOURCE_DIR}/src/utils/sqlite3.c")
set(MEMORY_SRC "${CMAKE_SOURCE_DIR}/src/core/memory.c")

set_source_files_properties(${SQLITE3_SRC} PROPERTIES COMPILE_FLAGS "-w")

if(CMAKE_SYSTEM_PROCESSOR MATCHES "aarch64|arm64")
    set_source_files_properties(${SQLITE_VEC_SRC}
        PROPERTIES COMPILE_FLAGS "-w -DSQLITE_CORE -DSQLITE_VEC_ENABLE_NEON"
    )
elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|amd64")
    set_source_files_properties(${SQLITE_VEC_SRC}
        PROPERTIES COMPILE_FLAGS "-w -DSQLITE_CORE -DSQLITE_VEC_ENABLE_AVX -mavx"
    )
else()
    set_source_files_properties(${SQLITE_VEC_SRC}
        PROPERTIES COMPILE_FLAGS "-w -DSQLITE_CORE"
    )
endif()

set_source_files_properties(${MEMORY_SRC} PROPERTIES COMPILE_FLAGS "-DSQLITE_CORE")


# Link libraries
if(CMAKE_CROSSCOMPILING)
    target_link_libraries(unit_tests PRIVATE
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
    target_link_libraries(unit_tests PRIVATE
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

# Add Sanitizer Link Flags for Debug Build (Moved to end of file)

# Register test
add_test(NAME unit_tests COMMAND unit_tests)

# --- Network Tests ---

add_executable(network_tests
    unit/test_network.c
    unit/network_mocks.c
    ${CMAKE_SOURCE_DIR}/src/network/llm_client.c
)

target_include_directories(network_tests PRIVATE
    ${CMAKE_SOURCE_DIR}/src
    ${CMAKE_SOURCE_DIR}/tests/framework
    ${CMAKE_SOURCE_DIR}/tests/unit
)

target_compile_definitions(network_tests PRIVATE sleep=mock_sleep)

target_compile_options(network_tests PRIVATE -Wall -Wextra)

target_link_libraries(network_tests PRIVATE
    m
    pthread
    ${CURL_LIBRARIES}
    OpenSSL::SSL
    OpenSSL::Crypto
    ZLIB::ZLIB
    dl
)

add_test(NAME network_tests COMMAND network_tests)

# --- Integration Tests ---

# test_mqtt: Requires real MQTT Broker
add_executable(test_mqtt
    integration/test_mqtt.c
    ${CMAKE_SOURCE_DIR}/src/network/mqtt_client.c
    ${CMAKE_SOURCE_DIR}/src/core/ipc.c
    ${CMAKE_SOURCE_DIR}/src/utils/logger.c
    ${CMAKE_SOURCE_DIR}/src/utils/cJSON.c
)

target_include_directories(test_mqtt PRIVATE
    ${CMAKE_SOURCE_DIR}/src
    ${CMAKE_SOURCE_DIR}/third_party/paho.mqtt.c/src
)

target_link_libraries(test_mqtt PRIVATE
    m
    paho-mqtt3cs-static
    pthread
    OpenSSL::SSL
    OpenSSL::Crypto
    ZLIB::ZLIB
)

# Register test
add_test(NAME integration_mqtt COMMAND test_mqtt)

# --- Manual RAG Test ---

add_executable(test_rag_manual
    test_rag_manual.c
    ${CMAKE_SOURCE_DIR}/src/core/memory.c
    ${CMAKE_SOURCE_DIR}/src/embedding/embedding.cpp
    ${CMAKE_SOURCE_DIR}/src/utils/sqlite3.c
    ${CMAKE_SOURCE_DIR}/src/utils/sqlite-vec.c
    ${CMAKE_SOURCE_DIR}/src/utils/cJSON.c
    ${CMAKE_SOURCE_DIR}/src/utils/logger.c
    ${CMAKE_SOURCE_DIR}/src/utils/sds.c
    ${CMAKE_SOURCE_DIR}/src/utils/thread_pool.c
    ${CMAKE_SOURCE_DIR}/src/network/llm_client.c
    ${CMAKE_SOURCE_DIR}/src/network/model_driver/model_driver_volcengine.c
)

target_include_directories(test_rag_manual PRIVATE
    ${CMAKE_SOURCE_DIR}/src
    ${CMAKE_SOURCE_DIR}/third_party/llama.cpp/include
    ${CMAKE_SOURCE_DIR}/third_party/llama.cpp/ggml/include
    ${CURL_INCLUDE_DIRS}
)

# Apply same properties as main executable for sqlite-vec
if(CMAKE_SYSTEM_PROCESSOR MATCHES "aarch64|arm64")
    set_source_files_properties(${CMAKE_SOURCE_DIR}/src/utils/sqlite-vec.c 
        PROPERTIES COMPILE_FLAGS "-w -DSQLITE_CORE -DSQLITE_VEC_ENABLE_NEON"
    )
elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|amd64")
    set_source_files_properties(${CMAKE_SOURCE_DIR}/src/utils/sqlite-vec.c 
        PROPERTIES COMPILE_FLAGS "-w -DSQLITE_CORE -DSQLITE_VEC_ENABLE_AVX -mavx"
    )
else()
    set_source_files_properties(${CMAKE_SOURCE_DIR}/src/utils/sqlite-vec.c 
        PROPERTIES COMPILE_FLAGS "-w -DSQLITE_CORE"
    )
endif()

set_source_files_properties(${CMAKE_SOURCE_DIR}/src/core/memory.c PROPERTIES COMPILE_FLAGS "-DSQLITE_CORE")
set_source_files_properties(${CMAKE_SOURCE_DIR}/src/utils/sqlite3.c PROPERTIES COMPILE_FLAGS "-w")

target_link_libraries(test_rag_manual PRIVATE
    m
    pthread
    ${CURL_LIBRARIES}
    OpenSSL::SSL
    OpenSSL::Crypto
    ZLIB::ZLIB
    llama
    ggml
    dl
)


# --- MCP Test ---
add_executable(test_mcp_manual
    test_mcp_manual.c
    ${CMAKE_SOURCE_DIR}/src/mcp/client/http_client.c
    ${CMAKE_SOURCE_DIR}/src/core/ipc.c
    ${CMAKE_SOURCE_DIR}/src/utils/logger.c
    ${CMAKE_SOURCE_DIR}/src/utils/sds.c
    ${CMAKE_SOURCE_DIR}/src/utils/cJSON.c
)

target_include_directories(test_mcp_manual PRIVATE
    ${CMAKE_SOURCE_DIR}/src
    ${CURL_INCLUDE_DIRS}
)

target_link_libraries(test_mcp_manual PRIVATE
    m
    pthread
    ${CURL_LIBRARIES}
    OpenSSL::SSL
    OpenSSL::Crypto
    ZLIB::ZLIB
    dl
)

add_test(NAME manual_mcp COMMAND test_mcp_manual)

# --- Sanitizers ---
if(CMAKE_BUILD_TYPE STREQUAL "Debug")
    message(STATUS "Debug build detected: Enabling AddressSanitizer and UndefinedBehaviorSanitizer for tests")
    target_link_libraries(unit_tests PRIVATE -fsanitize=address -fsanitize=undefined)
    target_link_libraries(network_tests PRIVATE -fsanitize=address -fsanitize=undefined)
    target_link_libraries(test_mqtt PRIVATE -fsanitize=address -fsanitize=undefined)
    target_link_libraries(test_rag_manual PRIVATE -fsanitize=address -fsanitize=undefined)
    target_link_libraries(test_mcp_manual PRIVATE -fsanitize=address -fsanitize=undefined)
endif()
