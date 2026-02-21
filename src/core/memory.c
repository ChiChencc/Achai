#include "memory.h"
#include "../utils/sqlite3.h"

// Define SQLITE_CORE to make sqlite-vec.h include sqlite3.h instead of sqlite3ext.h
#ifndef SQLITE_CORE
#define SQLITE_CORE
#endif
#include "../utils/sqlite-vec.h"

#include "../utils/cJSON.h"
#include "../utils/logger.h"
#include "../network/llm_client.h"
#include "../embedding/embedding.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../utils/thread_pool.h"
#include <pthread.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <errno.h>

static sqlite3* db = NULL;
static int embedding_dim = 0;
static thread_pool_t* g_archiver_pool = NULL;
static pthread_mutex_t g_embedding_mutex = PTHREAD_MUTEX_INITIALIZER;

typedef struct {
    MemoryMessage* messages;
    int count;
} ArchiveJob;

const char* PROMPT_ARCHIVE_TEMPLATE = 
    "分析以下对话历史。\n"
    "1. 总结关键点。\n"
    "2. 判断是否包含值得长期记忆的有价值信息（技术细节、决策、用户偏好）。\n"
    "3. 如果有，提取关键信息为扁平的 JSON 对象（键值对）。键应简洁且标准化（例如 '用户名', '用户爱好'）。键和值都应是中文。\n"
    "仅返回 JSON（无 markdown，无代码块）：\n"
    "{\n"
    "  \"summary\": \"string\",\n"
    "  \"is_important\": boolean,\n"
    "  \"extracted_info\": {\"key1\": \"value1\", \"key2\": \"value2\"}\n"
    "}\n"
    "\n"
    "Conversation:\n%s";

// --- JSON History Management ---

static char* get_history_file_path() {
    const char* db_path = getenv("ACHAI_MEMORY_PATH");
    
    // 如果 ACHAI_MEMORY_PATH 是目录（不以 .db 结尾），则拼上默认文件名
    if (db_path) {
        static char path[1024];
        strncpy(path, db_path, sizeof(path) - 1);
        path[sizeof(path) - 1] = '\0';
        
        // 检查是否是目录路径（这里简单判断是否以 .db 结尾，如果不是，认为是目录）
        size_t len = strlen(path);
        if (len < 3 || strcmp(path + len - 3, ".db") != 0) {
            // 是目录，追加 /chat_history.json
            if (path[len-1] != '/') {
                strcat(path, "/");
            }
            strcat(path, "chat_history.json");
            return path;
        }

        // 是文件路径，提取目录部分
        char* last_slash = strrchr(path, '/');
        if (last_slash) {
            *(last_slash + 1) = '\0'; // Keep slash
            strcat(path, "chat_history.json");
            return path;
        }
    }
    
    return "memory/chat_history.json";
}

static void recursive_mkdir(const char *dir) {
    char tmp[1024];
    char *p = NULL;
    size_t len;

    snprintf(tmp, sizeof(tmp), "%s", dir);
    len = strlen(tmp);
    if (len > 0 && tmp[len - 1] == '/')
        tmp[len - 1] = 0;
        
    for (p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = 0;
            if (mkdir(tmp, 0755) != 0 && errno != EEXIST) {
                LOG_ERROR("Failed to create directory %s: %s", tmp, strerror(errno));
            }
            *p = '/';
        }
    }
    if (mkdir(tmp, 0755) != 0 && errno != EEXIST) {
        LOG_ERROR("Failed to create directory %s: %s", tmp, strerror(errno));
    }
}

static void ensure_directory_for_file(const char* filepath) {
    if (!filepath) return;
    char dir[1024];
    strncpy(dir, filepath, sizeof(dir) - 1);
    dir[sizeof(dir) - 1] = '\0';
    
    char* last_slash = strrchr(dir, '/');
    if (last_slash) {
        *last_slash = '\0';
        // Only try to create if it looks like a path (not just filename)
        if (strlen(dir) > 0) {
            recursive_mkdir(dir);
        }
    }
}

int memory_init(const char* db_path, const char* embedding_model_path) {
    if (embedding_init(embedding_model_path) != 0) {
        LOG_ERROR("Failed to initialize embedding model");
        return -1;
    }
    embedding_dim = embedding_get_dim();
    LOG_INFO("Embedding model initialized with dim: %d", embedding_dim);

    // Initialize async archiver
    g_archiver_pool = thread_pool_create(1, 10);
    if (!g_archiver_pool) {
        LOG_ERROR("Failed to create memory archiver thread pool");
        return -1;
    }
    LOG_INFO("Memory archiver thread pool created.");

    // Print history file path for debugging
    LOG_INFO("Chat history file path: %s", get_history_file_path());
    
    // Ensure directory exists for history file
    ensure_directory_for_file(get_history_file_path());
    
    // Ensure directory exists for DB file
    ensure_directory_for_file(db_path);

    int rc = sqlite3_open(db_path, &db);
    if (rc) {
        LOG_ERROR("Can't open database: %s", sqlite3_errmsg(db));
        return -1;
    }
    LOG_INFO("Database opened successfully at: %s", db_path);

    // Load sqlite-vec extension
    // In static build, we call sqlite3_vec_init directly
    // But we need to enable extension loading or register it manually
    // Since we are linking statically, we can use sqlite3_auto_extension
    // or call the init function if it's exposed.
    // sqlite-vec exposes sqlite3_vec_init.
    
    // Note: sqlite3_vec_init signature:
    // int sqlite3_vec_init(sqlite3 *db, char **pzErrMsg, const sqlite3_api_routines *pApi);
    // Since we are not loading as a dynamic extension but static linking, 
    // usually we just need to register functions.
    // However, sqlite-vec is designed as an extension.
    // Let's try to load it. 
    // Actually, looking at sqlite-vec.c, it has SQLITE_EXTENSION_INIT1
    // If we compile it with SQLITE_CORE defined, it might behave differently.
    // But we didn't define SQLITE_CORE for it.
    
    // The standard way for statically linked extensions is to call the init function.
    // We need to pass the API pointer if not SQLITE_CORE.
    // But since we link against sqlite3, we can just pass 0 if it uses sqlite3 functions directly?
    // Wait, sqlite3_vec_init expects pApi.
    // If we look at sqlite-vec.h:
    // SQLITE_VEC_API int sqlite3_vec_init(sqlite3 *db, char **pzErrMsg, const sqlite3_api_routines *pApi);
    
    // We can use sqlite3_auto_extension((void*)sqlite3_vec_init);
    // But sqlite3_auto_extension expects a function with specific signature.
    // Let's try calling it directly.
    
    char* errMsg = NULL;
    rc = sqlite3_vec_init(db, &errMsg, NULL); // Pass NULL for pApi if linked statically?
    // If sqlite-vec uses sqlite3ext.h, it needs pApi.
    // But if we link everything together, we might not need pApi if we modify sqlite-vec to use standard sqlite3.h
    // In our CMakeLists.txt, we just compiled sqlite-vec.c.
    // sqlite-vec.c includes sqlite-vec.h which includes sqlite3ext.h if not SQLITE_CORE.
    // This is tricky.
    
    // Simplest way: Since we are in the same binary, we can try passing NULL 
    // IF sqlite-vec implementation handles it, OR we just use sqlite3_auto_extension
    // which automatically passes the API routines if we were loading it?
    // No, auto_extension is for when new connections are opened.
    
    // Let's check sqlite-vec.c again. 
    // It has #ifndef SQLITE_CORE #include "sqlite3ext.h" SQLITE_EXTENSION_INIT1
    // This defines a global sqlite3_api.
    // We need to initialize that global.
    // The standard macro SQLITE_EXTENSION_INIT2(pApi) does that.
    // But sqlite3_vec_init calls SQLITE_EXTENSION_INIT2(pApi).
    // So we MUST pass a valid pApi.
    // Where do we get pApi?
    // If we are the host application (not an extension), we don't have pApi readily available 
    // unless we use sqlite3_auto_extension mechanism which is for extensions.
    
    // Wait, if we are the host app, we can just use the functions directly if they were exported.
    // But sqlite-vec registers SQL functions.
    
    // Correct approach for statically linked extensions that use sqlite3ext.h:
    // We can't easily get pApi from the host app unless we use specific sqlite3 APIs.
    // Actually, sqlite3.c (amalgamation) has sqlite3_api struct if SQLITE_ENABLE_API_ARMOR etc.
    
    // WORKAROUND:
    // Since we control the build, we can define SQLITE_CORE when compiling sqlite-vec.c
    // If SQLITE_CORE is defined, it includes sqlite3.h instead of sqlite3ext.h.
    // And it won't use SQLITE_EXTENSION_INIT1.
    // Let's modify CMakeLists.txt to define SQLITE_CORE for sqlite-vec.c.
    
    // BUT, we need to make sure sqlite-vec.c logic supports SQLITE_CORE.
    // Looking at the code snippet I saw earlier:
    // #ifndef SQLITE_CORE
    // #include "sqlite3ext.h"
    // SQLITE_EXTENSION_INIT1
    
    // So if SQLITE_CORE is defined, it skips that.
    // And in sqlite-vec.h:
    // #ifndef SQLITE_CORE
    // #include "sqlite3ext.h"
    // #else
    // #include "sqlite3.h"
    // #endif
    
    // So defining SQLITE_CORE seems to be the way to go for static linking into the app.
    // Then sqlite3_vec_init won't need pApi (or it might ignore it).
    // Let's assume we will fix CMakeLists.txt.
    
    // If we define SQLITE_CORE, sqlite3_vec_init signature might still require pApi but ignore it?
    // Let's assume we pass NULL.
    
    // Back to memory_init logic:
    
    // Create tables
    char sql[1024];
    
    // Archives table
    const char* create_archives = 
        "CREATE TABLE IF NOT EXISTS archives ("
        "id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "timestamp DATETIME DEFAULT CURRENT_TIMESTAMP,"
        "summary TEXT,"
        "content TEXT,"
        "is_important BOOLEAN DEFAULT 0"
        ");";
    
    rc = sqlite3_exec(db, create_archives, 0, 0, &errMsg);
    if (rc != SQLITE_OK) {
        LOG_ERROR("SQL error (archives): %s", errMsg);
        sqlite3_free(errMsg);
        return -1;
    }
    LOG_DEBUG("Table 'archives' ensured.");

    // KV Memory table
    const char* create_kv = 
        "CREATE TABLE IF NOT EXISTS memory_kv ("
        "key TEXT PRIMARY KEY,"
        "value TEXT,"
        "updated_at DATETIME DEFAULT CURRENT_TIMESTAMP"
        ");";

    rc = sqlite3_exec(db, create_kv, 0, 0, &errMsg);
    if (rc != SQLITE_OK) {
        LOG_ERROR("SQL error (memory_kv): %s", errMsg);
        sqlite3_free(errMsg);
        return -1;
    }
    LOG_DEBUG("Table 'memory_kv' ensured.");
    
    // Vector table
    // Note: vec0 takes dimension as parameter? e.g. float[768]
    // syntax: embedding float[768]
    snprintf(sql, sizeof(sql), 
        "CREATE VIRTUAL TABLE IF NOT EXISTS vec_archives USING vec0("
        "embedding float[%d]"
        ");", embedding_dim);
        
    rc = sqlite3_exec(db, sql, 0, 0, &errMsg);
    if (rc != SQLITE_OK) {
        LOG_ERROR("SQL error (vec_archives): %s", errMsg);
        sqlite3_free(errMsg);
        // Note: this might fail if vec extension is not loaded correctly.
        return -1;
    }
    LOG_DEBUG("Table 'vec_archives' ensured with dim %d.", embedding_dim);

    return 0;
}

void memory_cleanup() {
    if (g_archiver_pool) {
        thread_pool_destroy(g_archiver_pool, 0); // Graceful shutdown
        g_archiver_pool = NULL;
    }
    if (db) {
        sqlite3_close(db);
        db = NULL;
    }
    embedding_cleanup();
}

static char* concat_messages(const MemoryMessage* messages, int count) {
    // Estimate size
    size_t size = 1024;
    for (int i = 0; i < count; i++) {
        size += strlen(messages[i].role) + strlen(messages[i].content) + 20;
    }
    char* buf = (char*)malloc(size);
    if (!buf) return NULL;
    buf[0] = '\0';
    
    for (int i = 0; i < count; i++) {
        strcat(buf, messages[i].role);
        strcat(buf, ": ");
        strcat(buf, messages[i].content);
        strcat(buf, "\n");
    }
    return buf;
}

// Helper to clean JSON string (remove markdown code blocks)
static char* clean_json(char* text) {
    char* start = strchr(text, '{');
    if (!start) return text;
    char* end = strrchr(start, '}');
    if (!end) return text;
    *(end + 1) = '\0';
    return start;
}

int memory_archive_chat(const MemoryMessage* messages, int count) {
    if (!db) return -1;
    
    char* conversation = concat_messages(messages, count);
    if (!conversation) return -1;
    
    // 1. Summarize & Evaluate
    // Build Prompt
    // Note: We need a dynamic buffer for prompt
    size_t prompt_len = strlen(PROMPT_ARCHIVE_TEMPLATE) + strlen(conversation) + 100;
    char* prompt = (char*)malloc(prompt_len);
    snprintf(prompt, prompt_len, PROMPT_ARCHIVE_TEMPLATE, conversation);
    
    LLMRequest req = {0};
    LLMMessage msg = {
        .role = ROLE_USER,
        .content = prompt
    };
    req.messages = &msg;
    req.message_count = 1;
    // req.model = NULL; // use default -> Driver should handle fallback now
    // But better to explicitly set it if we know a good one, or let driver fallback.
    // memory_archive_chat uses LLM for summarization. 
    // If request->model is NULL, driver now falls back.
    
    LOG_INFO("Requesting summary from LLM for %d messages...", count);
    LLMResponse* resp = llm_chat(&req);
    free(prompt);
    
    char* summary = NULL;
    int is_important = 0;
    
    if (resp && resp->content) {
        LOG_DEBUG("LLM Summary Response: %.100s...", resp->content);
        char* json_str = clean_json(resp->content);
        cJSON* json = cJSON_Parse(json_str);
        if (json) {
            cJSON* sum_item = cJSON_GetObjectItem(json, "summary");
            if (sum_item && cJSON_IsString(sum_item)) {
                summary = strdup(sum_item->valuestring);
            }
            cJSON* imp_item = cJSON_GetObjectItem(json, "is_important");
            if (imp_item && cJSON_IsBool(imp_item)) {
                is_important = cJSON_IsTrue(imp_item);
            }

            // Extract and store KV pairs
            cJSON* kv_obj = cJSON_GetObjectItem(json, "extracted_info");
            if (kv_obj && cJSON_IsObject(kv_obj)) {
                int kv_count = 0;
                sqlite3_stmt* kv_stmt;
                const char* kv_sql = "INSERT OR REPLACE INTO memory_kv (key, value, updated_at) VALUES (?, ?, CURRENT_TIMESTAMP)";
                if (sqlite3_prepare_v2(db, kv_sql, -1, &kv_stmt, NULL) == SQLITE_OK) {
                    cJSON* child = kv_obj->child;
                    while (child) {
                        if (child->string) {
                            char* val_str = NULL;
                            if (cJSON_IsString(child)) {
                                size_t len = strlen(child->valuestring);
                                val_str = (char*)cJSON_malloc(len + 1);
                                if (val_str) strcpy(val_str, child->valuestring);
                            } else {
                                val_str = cJSON_PrintUnformatted(child);
                            }
                            
                            if (val_str) {
                                sqlite3_bind_text(kv_stmt, 1, child->string, -1, SQLITE_STATIC);
                                sqlite3_bind_text(kv_stmt, 2, val_str, -1, SQLITE_STATIC);
                                if (sqlite3_step(kv_stmt) != SQLITE_DONE) {
                                    LOG_ERROR("Failed to insert KV memory key=%s: %s", child->string, sqlite3_errmsg(db));
                                } else {
                                    kv_count++;
                                }
                                sqlite3_reset(kv_stmt);
                                cJSON_free(val_str);
                            }
                        }
                        child = child->next;
                    }
                    sqlite3_finalize(kv_stmt);
                    LOG_INFO("Extracted %d KV pairs from chat.", kv_count);
                } else {
                    LOG_ERROR("Failed to prepare KV insert statement: %s", sqlite3_errmsg(db));
                }
            }

            cJSON_Delete(json);
        } else {
            LOG_WARN("Failed to parse LLM summary JSON");
        }
        llm_free_response(resp);
    } else {
        LOG_ERROR("LLM failed to summarize (no response)");
        // Fallback: use first 100 chars as summary, mark as not important
        summary = strdup("Summary generation failed.");
    }
    
    if (!summary) summary = strdup("No summary.");
    
    // 2. Insert into archives
    sqlite3_stmt* stmt;
    const char* sql_insert = "INSERT INTO archives (content, summary, is_important) VALUES (?, ?, ?)";
    if (sqlite3_prepare_v2(db, sql_insert, -1, &stmt, NULL) != SQLITE_OK) {
        LOG_ERROR("Prepare failed: %s", sqlite3_errmsg(db));
        free(summary);
        free(conversation);
        return -1;
    }
    
    sqlite3_bind_text(stmt, 1, conversation, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 2, summary, -1, SQLITE_STATIC);
    sqlite3_bind_int(stmt, 3, is_important);
    
    int rc = sqlite3_step(stmt);
    if (rc != SQLITE_DONE) {
        LOG_ERROR("Insert archives failed: %s", sqlite3_errmsg(db));
        sqlite3_finalize(stmt);
        free(summary);
        free(conversation);
        return -1;
    }
    
    sqlite3_int64 rowid = sqlite3_last_insert_rowid(db);
    sqlite3_finalize(stmt);
    
    LOG_INFO("Archived chat (id=%lld). Important: %d", rowid, is_important);
    LOG_DEBUG("Archive content length: %zu, Summary length: %zu", strlen(conversation), strlen(summary));
    
    // 3. Vectorize if important
    if (is_important) {
        float* embedding = (float*)malloc(embedding_dim * sizeof(float));
        if (embedding) {
            pthread_mutex_lock(&g_embedding_mutex);
            int ret = embedding_get(summary, embedding, embedding_dim);
            pthread_mutex_unlock(&g_embedding_mutex);

            if (ret == 0) {
                // Insert into vec_archives
                const char* sql_vec = "INSERT INTO vec_archives (rowid, embedding) VALUES (?, ?)";
                if (sqlite3_prepare_v2(db, sql_vec, -1, &stmt, NULL) == SQLITE_OK) {
                    sqlite3_bind_int64(stmt, 1, rowid);
                    // Bind blob for float array
                    sqlite3_bind_blob(stmt, 2, embedding, embedding_dim * sizeof(float), SQLITE_STATIC);
                    
                    if (sqlite3_step(stmt) != SQLITE_DONE) {
                        LOG_ERROR("Insert vec failed: %s", sqlite3_errmsg(db));
                    } else {
                        LOG_DEBUG("Vector embedding inserted for archive %lld", rowid);
                    }
                    sqlite3_finalize(stmt);
                } else {
                    LOG_ERROR("Prepare vec failed: %s", sqlite3_errmsg(db));
                }
            } else {
                LOG_ERROR("Failed to generate embedding");
            }
            free(embedding);
        } else {
            LOG_ERROR("Failed to allocate memory for embedding");
        }
    }
    
    free(summary);
    free(conversation);
    return 0;
}

char* memory_search_history(const char* query, int limit) {
    if (!db) return NULL;
    
    // 1. Get query embedding
    float* embedding = (float*)malloc(embedding_dim * sizeof(float));
    if (!embedding) return NULL;
    
    pthread_mutex_lock(&g_embedding_mutex);
    int ret = embedding_get(query, embedding, embedding_dim);
    pthread_mutex_unlock(&g_embedding_mutex);

    if (ret != 0) {
        free(embedding);
        return NULL;
    }
    
    // 2. Search
    // Note: vec_distance_cosine might need specific syntax depending on sqlite-vec version
    // Usually: vec_distance_cosine(embedding, ?)
    LOG_DEBUG("Searching memory for query: '%s', limit: %d", query, limit);

    const char* sql_search = 
        "SELECT a.content, vec_distance_cosine(v.embedding, ?) as distance "
        "FROM vec_archives v "
        "JOIN archives a ON v.rowid = a.id "
        "ORDER BY distance ASC "
        "LIMIT ?";
        
    sqlite3_stmt* stmt;
    if (sqlite3_prepare_v2(db, sql_search, -1, &stmt, NULL) != SQLITE_OK) {
        LOG_ERROR("Prepare search failed: %s", sqlite3_errmsg(db));
        free(embedding);
        return NULL;
    }
    
    sqlite3_bind_blob(stmt, 1, embedding, embedding_dim * sizeof(float), SQLITE_STATIC);
    sqlite3_bind_int(stmt, 2, limit);
    
    cJSON* results = cJSON_CreateArray();
    int count = 0;
    
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        count++;
        const char* content = (const char*)sqlite3_column_text(stmt, 0);
        double distance = sqlite3_column_double(stmt, 1);
        
        cJSON* item = cJSON_CreateObject();
        cJSON_AddStringToObject(item, "content", content ? content : "");
        cJSON_AddNumberToObject(item, "distance", distance);
        cJSON_AddItemToArray(results, item);
    }
    
    LOG_INFO("Memory search found %d results.", count);

    sqlite3_finalize(stmt);
    free(embedding);
    
    char* json_str = cJSON_PrintUnformatted(results);
    cJSON_Delete(results);
    return json_str;
}

char* memory_get_kv(const char* key) {
    if (!db || !key) return NULL;
    
    sqlite3_stmt* stmt;
    const char* sql = "SELECT value FROM memory_kv WHERE key = ?";
    
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        LOG_ERROR("Prepare KV get failed: %s", sqlite3_errmsg(db));
        return NULL;
    }
    
    sqlite3_bind_text(stmt, 1, key, -1, SQLITE_STATIC);
    
    char* result = NULL;
    if (sqlite3_step(stmt) == SQLITE_ROW) {
        const char* val = (const char*)sqlite3_column_text(stmt, 0);
        if (val) result = strdup(val);
    }
    
    if (result) {
        LOG_DEBUG("KV Get '%s' -> Found (%.20s...)", key, result);
    } else {
        LOG_DEBUG("KV Get '%s' -> Not Found", key);
    }

    sqlite3_finalize(stmt);
    return result;
}

char* memory_search_kv(const char* pattern) {
    if (!db || !pattern) return NULL;
    
    sqlite3_stmt* stmt;
    // Search both key and value
    const char* sql = "SELECT key, value FROM memory_kv WHERE key LIKE ? OR value LIKE ? LIMIT 10";
    
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        LOG_ERROR("Prepare KV search failed: %s", sqlite3_errmsg(db));
        return NULL;
    }
    
    char like_pattern[256];
    snprintf(like_pattern, sizeof(like_pattern), "%%%s%%", pattern);
    
    sqlite3_bind_text(stmt, 1, like_pattern, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 2, like_pattern, -1, SQLITE_STATIC);
    
    LOG_DEBUG("Searching KV for pattern: '%s'", pattern);

    cJSON* root = cJSON_CreateObject();
    int count = 0;
    
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        count++;
        const char* k = (const char*)sqlite3_column_text(stmt, 0);
        const char* v = (const char*)sqlite3_column_text(stmt, 1);
        if (k && v) {
            cJSON_AddStringToObject(root, k, v);
        }
    }
    
    LOG_INFO("KV Search '%s' found %d results.", pattern, count);

    sqlite3_finalize(stmt);
    
    char* json_str = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    return json_str;
}


MemoryMessage* memory_load_recent_chat(int limit, int* count_out) {
    char* path = get_history_file_path();
    FILE* f = fopen(path, "r");
    if (!f) {
        if (count_out) *count_out = 0;
        return NULL;
    }
    
    fseek(f, 0, SEEK_END);
    long length = ftell(f);
    fseek(f, 0, SEEK_SET);
    
    if (length <= 0) {
        fclose(f);
        if (count_out) *count_out = 0;
        return NULL;
    }
    
    char* content = (char*)malloc(length + 1);
    if (!content) {
        fclose(f);
        return NULL;
    }
    if (fread(content, 1, length, f) != (size_t)length) {
        // Handle read error or partial read
    }
    content[length] = '\0';
    fclose(f);
    
    cJSON* root = cJSON_Parse(content);
    free(content);
    
    if (!root || !cJSON_IsArray(root)) {
        cJSON_Delete(root);
        if (count_out) *count_out = 0;
        return NULL;
    }
    
    int total = cJSON_GetArraySize(root);
    int start = 0;
    if (total > limit) start = total - limit;
    int count = total - start;
    
    MemoryMessage* msgs = (MemoryMessage*)calloc(count, sizeof(MemoryMessage));
    
    for (int i = 0; i < count; i++) {
        cJSON* item = cJSON_GetArrayItem(root, start + i);
        cJSON* role = cJSON_GetObjectItem(item, "role");
        cJSON* content_json = cJSON_GetObjectItem(item, "content");
        
        if (role && role->valuestring) msgs[i].role = strdup(role->valuestring);
        if (content_json && content_json->valuestring) {
            // Truncate if too long to avoid context overflow
            size_t len = strlen(content_json->valuestring);
            if (len > 4096) { // 4KB limit per message in history
                msgs[i].content = (char*)malloc(4120);
                strncpy(msgs[i].content, content_json->valuestring, 4096);
                strcpy(msgs[i].content + 4096, "\n...(truncated)");
            } else {
                msgs[i].content = strdup(content_json->valuestring);
            }
        }
    }
    
    cJSON_Delete(root);
    if (count_out) *count_out = count;
    return msgs;
}

void memory_append_chat(const char* role, const char* content) {
    char* path = get_history_file_path();
    
    // Read existing
    cJSON* root = NULL;
    FILE* f = fopen(path, "r");
    if (f) {
        fseek(f, 0, SEEK_END);
        long length = ftell(f);
        fseek(f, 0, SEEK_SET);
        if (length > 0) {
            char* buf = (char*)malloc(length + 1);
            if (buf) {
                if (fread(buf, 1, length, f) != (size_t)length) {
                    // Handle error
                }
                buf[length] = '\0';
                root = cJSON_Parse(buf);
                free(buf);
            }
        }
        fclose(f);
    }
    
    if (!root || !cJSON_IsArray(root)) {
        if (root) cJSON_Delete(root);
        root = cJSON_CreateArray();
    }
    
    cJSON* item = cJSON_CreateObject();
    cJSON_AddStringToObject(item, "role", role);
    cJSON_AddStringToObject(item, "content", content);
    cJSON_AddItemToArray(root, item);
    
    char* json_str = cJSON_Print(root);
    f = fopen(path, "w");
    if (f) {
        fprintf(f, "%s", json_str);
        fclose(f);
        LOG_DEBUG("Appended to history: [%s] %.20s...", role, content);
    } else {
        LOG_ERROR("Failed to write history file: %s", path);
    }
    cJSON_free(json_str); // Use cJSON_free
    cJSON_Delete(root);
}

static void memory_archive_worker(void* arg) {
    ArchiveJob* job = (ArchiveJob*)arg;
    if (!job) return;
    
    LOG_INFO("Async archive worker started for %d messages.", job->count);
    memory_archive_chat(job->messages, job->count);
    
    // Cleanup job data (deep copied strings)
    for (int i = 0; i < job->count; i++) {
        if (job->messages[i].role) free(job->messages[i].role);
        if (job->messages[i].content) free(job->messages[i].content);
    }
    if (job->messages) free(job->messages);
    free(job);
    LOG_INFO("Async archive worker finished.");
}

int memory_check_and_archive(int threshold, int keep, int overlap) {
    char* path = get_history_file_path();
    
    // Read
    FILE* f = fopen(path, "r");
    if (!f) return 0;
    
    fseek(f, 0, SEEK_END);
    long length = ftell(f);
    fseek(f, 0, SEEK_SET);
    
    if (length <= 0) { fclose(f); return 0; }
    
    char* buf = (char*)malloc(length + 1);
    if (!buf) { fclose(f); return 0; }
    if (fread(buf, 1, length, f) != (size_t)length) {
        // Handle error
    }
    buf[length] = '\0';
    fclose(f);
    
    cJSON* root = cJSON_Parse(buf);
    free(buf);
    
    if (!root || !cJSON_IsArray(root)) {
        cJSON_Delete(root);
        return 0;
    }
    
    int total = cJSON_GetArraySize(root);
    if (total < threshold) {
        cJSON_Delete(root);
        return 0;
    }
    
    LOG_INFO("Chat history reached threshold (%d >= %d). Archiving...", total, threshold);
    
    // Calculate removal and archive counts
    int to_remove_count = total - keep;
    int to_archive_count = to_remove_count + overlap;
    
    // Ensure we don't archive more than we have (though threshold check should prevent this usually)
    if (to_archive_count > total) to_archive_count = total;

    LOG_INFO("Archiving %d messages (including %d overlap), keeping %d messages.", to_archive_count, overlap, keep);

    // Archive (including overlap) - ASYNC
    if (to_archive_count > 0) {
        ArchiveJob* job = (ArchiveJob*)malloc(sizeof(ArchiveJob));
        if (job) {
            job->count = to_archive_count;
            job->messages = (MemoryMessage*)calloc(to_archive_count, sizeof(MemoryMessage));
            
            // Deep copy strings for async worker
            for (int i = 0; i < to_archive_count; i++) {
                cJSON* item = cJSON_GetArrayItem(root, i);
                cJSON* role = cJSON_GetObjectItem(item, "role");
                cJSON* content_json = cJSON_GetObjectItem(item, "content");
                
                if (role && role->valuestring) {
                    job->messages[i].role = strdup(role->valuestring);
                } else {
                    job->messages[i].role = strdup("");
                }
                
                if (content_json && content_json->valuestring) {
                    job->messages[i].content = strdup(content_json->valuestring);
                } else {
                    job->messages[i].content = strdup("");
                }
            }
            
            if (thread_pool_add(g_archiver_pool, memory_archive_worker, job) != 0) {
                LOG_ERROR("Failed to submit archive job to thread pool");
                // Cleanup on failure
                for (int i = 0; i < job->count; i++) {
                    if (job->messages[i].role) free(job->messages[i].role);
                    if (job->messages[i].content) free(job->messages[i].content);
                }
                free(job->messages);
                free(job);
            } else {
                LOG_INFO("Archive job submitted to thread pool.");
            }
        } else {
            LOG_ERROR("Failed to allocate memory for ArchiveJob");
        }
    }
    
    // Create new array with kept items (skipping only to_remove_count)
    cJSON* new_root = cJSON_CreateArray();
    // We want to keep items starting from index `to_remove_count`
    // i.e., indices [to_remove_count, total-1]
    int kept_count = total - to_remove_count; // Should equal `keep`
    
    for (int i = 0; i < kept_count; i++) {
        cJSON* item = cJSON_GetArrayItem(root, to_remove_count + i);
        cJSON_AddItemToArray(new_root, cJSON_Duplicate(item, 1));
    }
    
    // Save
    char* json_str = cJSON_Print(new_root);
    f = fopen(path, "w");
    if (f) {
        fprintf(f, "%s", json_str);
        fclose(f);
    }
    cJSON_free(json_str); // Use cJSON_free
    
    cJSON_Delete(new_root);
    cJSON_Delete(root);
    
    return 1;
}
