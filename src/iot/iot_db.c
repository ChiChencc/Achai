#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../utils/sqlite3.h"
#include "iot_db.h"
#include "../utils/logger.h"

static sqlite3* g_db = NULL;

int iot_db_init(const char* db_path) {
    if (sqlite3_open(db_path, &g_db) != SQLITE_OK) {
        LOG_E("[IoT DB] Cannot open database: %s", sqlite3_errmsg(g_db));
        return -1;
    }

    const char* sql = 
        "CREATE TABLE IF NOT EXISTS iot_states ("
        "topic TEXT PRIMARY KEY,"
        "device_name TEXT,"
        "data_type INTEGER,"
        "unit TEXT,"
        "value TEXT,"
        "updated_at INTEGER"
        ");";

    char* err_msg = NULL;
    if (sqlite3_exec(g_db, sql, 0, 0, &err_msg) != SQLITE_OK) {
        LOG_E("[IoT DB] SQL error: %s", err_msg);
        sqlite3_free(err_msg);
        return -1;
    }

    LOG_I("[IoT DB] Initialized at %s", db_path);
    return 0;
}

int iot_db_update(const IoTDevice* device, const char* value) {
    if (!g_db || !device) return -1;

    const char* sql = "INSERT OR REPLACE INTO iot_states (topic, device_name, data_type, unit, value, updated_at) VALUES (?, ?, ?, ?, ?, ?);";
    sqlite3_stmt* stmt;

    if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        LOG_E("[IoT DB] Prepare failed: %s", sqlite3_errmsg(g_db));
        return -1;
    }

    sqlite3_bind_text(stmt, 1, device->topic, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 2, device->name, -1, SQLITE_STATIC);
    sqlite3_bind_int(stmt, 3, device->type);
    sqlite3_bind_text(stmt, 4, device->unit, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 5, value, -1, SQLITE_STATIC);
    sqlite3_bind_int64(stmt, 6, (long long)time(NULL));

    if (sqlite3_step(stmt) != SQLITE_DONE) {
        LOG_E("[IoT DB] Execution failed: %s", sqlite3_errmsg(g_db));
        sqlite3_finalize(stmt);
        return -1;
    }

    sqlite3_finalize(stmt);
    LOG_D("[IoT DB] Updated %s = %s", device->name, value);
    return 0;
}

int iot_db_get(IoTDevice* device) {
    if (!g_db || !device) return -1;

    const char* sql = "SELECT value, updated_at FROM iot_states WHERE topic = ?;";
    sqlite3_stmt* stmt;

    if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        return -1;
    }

    sqlite3_bind_text(stmt, 1, device->topic, -1, SQLITE_STATIC);

    int rc = sqlite3_step(stmt);
    if (rc == SQLITE_ROW) {
        const char* val = (const char*)sqlite3_column_text(stmt, 0);
        long long updated = sqlite3_column_int64(stmt, 1);
        
        if (val) strncpy(device->current_value, val, sizeof(device->current_value) - 1);
        device->last_update = (time_t)updated;
        
        sqlite3_finalize(stmt);
        return 0;
    }

    sqlite3_finalize(stmt);
    return -1; // Not found
}

void iot_db_close(void) {
    if (g_db) {
        sqlite3_close(g_db);
        g_db = NULL;
    }
}
