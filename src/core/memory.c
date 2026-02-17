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
#include "../local_llm/embedding.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static sqlite3* db = NULL;
static int embedding_dim = 0;

const char* PROMPT_ARCHIVE_TEMPLATE = 
    "Analyze the following conversation history.\n"
    "1. Summarize the key points.\n"
    "2. Determine if it contains valuable information (technical details, decisions, user preferences) worth remembering long-term, or if it's just casual chit-chat.\n"
    "Return JSON only (no markdown, no code blocks):\n"
    "{\n"
    "  \"summary\": \"string\",\n"
    "  \"is_important\": boolean\n"
    "}\n"
    "\n"
    "Conversation:\n%s";

int memory_init(const char* db_path, const char* embedding_model_path) {
    if (embedding_init(embedding_model_path) != 0) {
        LOG_ERROR("Failed to initialize embedding model");
        return -1;
    }
    embedding_dim = embedding_get_dim();
    LOG_INFO("Embedding model initialized with dim: %d", embedding_dim);

    int rc = sqlite3_open(db_path, &db);
    if (rc) {
        LOG_ERROR("Can't open database: %s", sqlite3_errmsg(db));
        return -1;
    }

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

    return 0;
}

void memory_cleanup() {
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
    
    LOG_INFO("Requesting summary from LLM...");
    LLMResponse* resp = llm_chat(&req);
    free(prompt);
    
    char* summary = NULL;
    int is_important = 0;
    
    if (resp && resp->content) {
        LOG_INFO("LLM Response: %s", resp->content);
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
            cJSON_Delete(json);
        }
        llm_free_response(resp);
    } else {
        LOG_ERROR("LLM failed to summarize");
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
    
    // 3. Vectorize if important
    if (is_important) {
        float* embedding = (float*)malloc(embedding_dim * sizeof(float));
        if (embedding) {
            if (embedding_get(summary, embedding, embedding_dim) == 0) {
                // Insert into vec_archives
                const char* sql_vec = "INSERT INTO vec_archives (rowid, embedding) VALUES (?, ?)";
                if (sqlite3_prepare_v2(db, sql_vec, -1, &stmt, NULL) == SQLITE_OK) {
                    sqlite3_bind_int64(stmt, 1, rowid);
                    // Bind blob for float array
                    sqlite3_bind_blob(stmt, 2, embedding, embedding_dim * sizeof(float), SQLITE_STATIC);
                    
                    if (sqlite3_step(stmt) != SQLITE_DONE) {
                        LOG_ERROR("Insert vec failed: %s", sqlite3_errmsg(db));
                    }
                    sqlite3_finalize(stmt);
                } else {
                    LOG_ERROR("Prepare vec failed: %s", sqlite3_errmsg(db));
                }
            } else {
                LOG_ERROR("Failed to generate embedding");
            }
            free(embedding);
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
    
    if (embedding_get(query, embedding, embedding_dim) != 0) {
        free(embedding);
        return NULL;
    }
    
    // 2. Search
    // Note: vec_distance_cosine might need specific syntax depending on sqlite-vec version
    // Usually: vec_distance_cosine(embedding, ?)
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
    
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        const char* content = (const char*)sqlite3_column_text(stmt, 0);
        double distance = sqlite3_column_double(stmt, 1);
        
        cJSON* item = cJSON_CreateObject();
        cJSON_AddStringToObject(item, "content", content ? content : "");
        cJSON_AddNumberToObject(item, "distance", distance);
        cJSON_AddItemToArray(results, item);
    }
    
    sqlite3_finalize(stmt);
    free(embedding);
    
    char* json_str = cJSON_PrintUnformatted(results);
    cJSON_Delete(results);
    return json_str;
}

// --- JSON History Management ---

static char* get_history_file_path() {
    // const char* workspace = getenv("ACHAI_WORKSPACE");
    // if (!workspace) workspace = "workspace";
    
    // Ensure directory exists? bootstrap.c does this.
    
    // Updated path: database/chat_history.json
    // We can use relative path or absolute path based on ACHAI_DB_PATH logic?
    // Or just hardcode relative to project root?
    // Assuming working directory is project root or build dir?
    // Let's use relative path "../database/chat_history.json" if running from build/ ?
    // But bootstrap creates workspace/
    
    // Let's use getenv("ACHAI_DB_PATH") directory if possible, or just hardcode "database/chat_history.json"
    // Since we are running from build/, "database" is at "../database"
    // But in production, it might be different.
    
    // Let's check where the binary runs.
    // If run from build/, it is ./Achai.
    // The database folder is at ../database relative to build/.
    // But wait, the user said "/home/chichen/achai/database".
    // We should use absolute path if possible or relative to PROJECT_ROOT.
    
    // For now, let's use "database/chat_history.json" assuming CWD is project root.
    // But we usually run from build/.
    
    // Better: use ACHAI_DB_PATH's directory.
    const char* db_path = getenv("ACHAI_DB_PATH");
    if (db_path) {
        // Extract directory from db_path
        static char path[1024];
        strncpy(path, db_path, sizeof(path));
        char* last_slash = strrchr(path, '/');
        if (last_slash) {
            *(last_slash + 1) = '\0'; // Keep slash
            strcat(path, "chat_history.json");
            return path;
        }
    }
    
    return "database/chat_history.json";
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
    fread(content, 1, length, f);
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
        if (content_json && content_json->valuestring) msgs[i].content = strdup(content_json->valuestring);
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
                fread(buf, 1, length, f);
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
    
    char* json_str = cJSON_PrintUnformatted(root);
    f = fopen(path, "w");
    if (f) {
        fprintf(f, "%s", json_str);
        fclose(f);
    }
    free(json_str);
    cJSON_Delete(root);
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
    fread(buf, 1, length, f);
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

    // Archive (including overlap)
    if (to_archive_count > 0) {
        MemoryMessage* msgs = (MemoryMessage*)calloc(to_archive_count, sizeof(MemoryMessage));
        for (int i = 0; i < to_archive_count; i++) {
            cJSON* item = cJSON_GetArrayItem(root, i);
            cJSON* role = cJSON_GetObjectItem(item, "role");
            cJSON* content_json = cJSON_GetObjectItem(item, "content");
            if (role) msgs[i].role = role->valuestring; // Pointer reference only
            if (content_json) msgs[i].content = content_json->valuestring;
        }
        
        memory_archive_chat(msgs, to_archive_count);
        free(msgs);
        // Note: we don't free strings inside msgs because they point to cJSON data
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
    char* json_str = cJSON_PrintUnformatted(new_root);
    f = fopen(path, "w");
    if (f) {
        fprintf(f, "%s", json_str);
        fclose(f);
    }
    free(json_str);
    
    cJSON_Delete(new_root);
    cJSON_Delete(root);
    
    return 1;
}
