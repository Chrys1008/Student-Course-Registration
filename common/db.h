#pragma once

#include <string>
#include "sqlite3.h"

// DB_PATH is defined by CMake (project root / registration.db), so Admin and
// Student always open the same file no matter where they are launched from.

namespace Db {

enum class AddResult { Ok, Duplicate, Error };

// Opens the database and creates the tables if needed.
// Returns nullptr on failure and fills `error`.
inline sqlite3* open(std::string& error) {
    sqlite3* db = nullptr;
    if (sqlite3_open(DB_PATH, &db) != SQLITE_OK) {
        error = sqlite3_errmsg(db);
        sqlite3_close(db);
        return nullptr;
    }

    const char* sql =
        "CREATE TABLE IF NOT EXISTS students ("
        "  student_id TEXT PRIMARY KEY,"
        "  password   TEXT NOT NULL"
        ");";
    char* err = nullptr;
    if (sqlite3_exec(db, sql, nullptr, nullptr, &err) != SQLITE_OK) {
        error = err ? err : "Unknown error creating tables";
        sqlite3_free(err);
        sqlite3_close(db);
        return nullptr;
    }
    return db;
}

inline AddResult addStudent(sqlite3* db, const std::string& id,
                            const std::string& password, std::string& error) {
    const char* sql = "INSERT INTO students (student_id, password) VALUES (?, ?);";
    sqlite3_stmt* stmt = nullptr;

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        error = sqlite3_errmsg(db);
        return AddResult::Error;
    }

    sqlite3_bind_text(stmt, 1, id.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, password.c_str(), -1, SQLITE_TRANSIENT);

    int rc = sqlite3_step(stmt);
    AddResult result = AddResult::Error;
    if (rc == SQLITE_DONE) {
        result = AddResult::Ok;
    } else if (rc == SQLITE_CONSTRAINT) {
        result = AddResult::Duplicate;
    } else {
        error = sqlite3_errmsg(db);
    }

    sqlite3_finalize(stmt);
    return result;
}

inline bool verifyStudent(sqlite3* db, const std::string& id,
                          const std::string& password) {
    const char* sql = "SELECT password FROM students WHERE student_id = ?;";
    sqlite3_stmt* stmt = nullptr;

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        return false;
    }

    sqlite3_bind_text(stmt, 1, id.c_str(), -1, SQLITE_TRANSIENT);

    bool ok = false;
    if (sqlite3_step(stmt) == SQLITE_ROW) {
        const unsigned char* stored = sqlite3_column_text(stmt, 0);
        ok = stored && password == reinterpret_cast<const char*>(stored);
    }

    sqlite3_finalize(stmt);
    return ok;
}

}  // namespace Db