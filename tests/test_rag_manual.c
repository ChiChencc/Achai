#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "utils/cJSON.h"
#include "core/memory.h"
#include "utils/logger.h"
#include "utils/sqlite3.h"

// Define SQLITE_CORE to make sqlite-vec.h include sqlite3.h instead of sqlite3ext.h
#ifndef SQLITE_CORE
#define SQLITE_CORE
#endif
#include "utils/sqlite-vec.h"

#include "embedding/embedding.h"

#define TEST_DB "test_rag.db"
#define TEST_EMBEDDING_MODEL "/home/chichen/achai/models/embedding/bge-small-zh-v1.5-f32.gguf"

// Externs to access internal DB if needed, or we just open our own connection
// memory.c has static db, so we can't access it directly unless we use sql commands via memory functions?
// No, memory functions don't expose raw SQL.
// But we can open the same DB file with another connection to insert data manually.

void print_search_results(const char* json_str) {
    if (!json_str) {
        printf("Results: (null)\n");
        return;
    }
    printf("Results: %s\n", json_str);
    cJSON_free((void*)json_str);
}

int main() {
    logger_init();
    LOG_I("Starting Memory RAG Test (Manual Insertion)...");

    remove(TEST_DB);

    // 1. Initialize Memory (Loads Embedding Model)
    if (memory_init(TEST_DB, TEST_EMBEDDING_MODEL) != 0) {
        LOG_E("Failed to initialize memory.");
        return 1;
    }

    // 2. Open DB locally to insert data manually
    sqlite3* db;
    if (sqlite3_open(TEST_DB, &db) != SQLITE_OK) {
        LOG_E("Failed to open DB manually.");
        return 1;
    }

    // Load vec extension manually for this connection
    char* errMsg = NULL;
    if (sqlite3_vec_init(db, &errMsg, NULL) != SQLITE_OK) {
        LOG_E("Failed to init sqlite-vec manually: %s", errMsg ? errMsg : "Unknown error");
        return 1;
    }

    // 3. Prepare Data
    const char* texts[] = {
        "Python is great for data science and AI.",
        "C++ provides high performance and low-level memory control.",
        "The Achai project is an AI agent written in C.",
        "I love eating pizza on Fridays."
    };
    int count = 4;
    int dim = embedding_get_dim();
    LOG_I("Embedding Dimension: %d", dim);

    for (int i = 0; i < count; i++) {
        const char* text = texts[i];
        
        // A. Insert into archives
        sqlite3_stmt* stmt;
        const char* sql_ins = "INSERT INTO archives (content, summary, is_important) VALUES (?, ?, 1)";
        sqlite3_prepare_v2(db, sql_ins, -1, &stmt, NULL);
        sqlite3_bind_text(stmt, 1, text, -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 2, "Manual Summary", -1, SQLITE_STATIC);
        sqlite3_step(stmt);
        sqlite3_int64 rowid = sqlite3_last_insert_rowid(db);
        sqlite3_finalize(stmt);
        
        // B. Generate Embedding
        float* emb = malloc(dim * sizeof(float));
        if (embedding_get(text, emb, dim) != 0) {
            LOG_E("Failed to generate embedding for: %s", text);
            free(emb);
            continue;
        }

        // Debug: Print first 5 dimensions
        printf("Embedding for '%s' (first 5): %f %f %f %f %f\n", 
               text, emb[0], emb[1], emb[2], emb[3], emb[4]);

        // C. Insert into vec_archives
        // Note: vec0 expects raw float array blob
        const char* sql_vec = "INSERT INTO vec_archives (rowid, embedding) VALUES (?, ?)";
        sqlite3_prepare_v2(db, sql_vec, -1, &stmt, NULL);
        sqlite3_bind_int64(stmt, 1, rowid);
        sqlite3_bind_blob(stmt, 2, emb, dim * sizeof(float), SQLITE_STATIC);
        
        if (sqlite3_step(stmt) != SQLITE_DONE) {
            LOG_E("Failed to insert vector: %s", sqlite3_errmsg(db));
        } else {
            LOG_I("Inserted: %s (ID: %lld)", text, rowid);
        }
        sqlite3_finalize(stmt);
        free(emb);
    }

    sqlite3_close(db);

    // 4. Test Search
    LOG_I("--- Searching: 'programming language' ---");
    char* res1 = memory_search_history("programming language", 2);
    print_search_results(res1);

    LOG_I("--- Searching: 'what is achai' ---");
    char* res2 = memory_search_history("what is achai", 1);
    print_search_results(res2);
    
    LOG_I("--- Searching: 'food' ---");
    char* res3 = memory_search_history("food", 1);
    print_search_results(res3);

    memory_cleanup();
    return 0;
}
