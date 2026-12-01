#pragma once

#include <string>
#include <vector>
#include "sqlite3.h"

// DB_PATH is defined by CMake (registration.db next to CMakeLists.txt), so
// Admin and Student always open the same file however they are launched.

namespace Db {

enum class Result { Ok, Duplicate, NotFound, Error };

namespace detail {

// Prepares `sql`, binds the text parameters in order, runs it once and maps
// the outcome to a Result. A primary-key clash is reported as Duplicate.
inline Result run(sqlite3* db, const char* sql,
                  const std::vector<std::string>& params, std::string& error) {
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        error = sqlite3_errmsg(db);
        return Result::Error;
    }

    for (size_t i = 0; i < params.size(); ++i) {
        sqlite3_bind_text(stmt, static_cast<int>(i) + 1, params[i].c_str(), -1,
                          SQLITE_TRANSIENT);
    }

    int rc = sqlite3_step(stmt);
    Result result = Result::Error;
    if (rc == SQLITE_DONE) {
        result = Result::Ok;
    } else if (rc == SQLITE_CONSTRAINT) {
        result = Result::Duplicate;
    } else {
        error = sqlite3_errmsg(db);
    }

    sqlite3_finalize(stmt);
    return result;
}

// True if exactly one row matches the ID and its stored password equals `password`.
inline bool verify(sqlite3* db, const char* sql, const std::string& id,
                   const std::string& password) {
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

}  // namespace detail

// Opens the database and creates the tables if needed. The default admin
// account (admin / admin) is added only while the admins table is empty.
// Returns nullptr on failure and fills `error`.
inline sqlite3* open(std::string& error) {
    sqlite3* db = nullptr;
    if (sqlite3_open(DB_PATH, &db) != SQLITE_OK) {
        error = sqlite3_errmsg(db);
        sqlite3_close(db);
        return nullptr;
    }

    const char* sql =
        // Needed so enrollments follow a student ID change / deletion and
        // a deleted course (see the enrollments table below).
        "PRAGMA foreign_keys = ON;"
        "CREATE TABLE IF NOT EXISTS students ("
        "  student_id TEXT PRIMARY KEY,"
        "  password   TEXT NOT NULL"
        ");"
        "CREATE TABLE IF NOT EXISTS admins ("
        "  admin_id TEXT PRIMARY KEY,"
        "  password TEXT NOT NULL"
        ");"
        // Course catalogue (managed by Admin, read by Student). Times are
        // zero-padded 24h "HH:MM" so they compare correctly as text.
        "CREATE TABLE IF NOT EXISTS courses ("
        "  course_id  TEXT PRIMARY KEY,"
        "  name       TEXT NOT NULL,"
        "  instructor TEXT NOT NULL DEFAULT '',"
        "  day        TEXT NOT NULL,"
        "  start_time TEXT NOT NULL,"
        "  end_time   TEXT NOT NULL,"
        "  capacity   INTEGER NOT NULL CHECK (capacity >= 0)"
        ");"
        // One row per (student, course) registration. Registration, cancel
        // and the schedule viewer should all read/write this table.
        "CREATE TABLE IF NOT EXISTS enrollments ("
        "  student_id TEXT NOT NULL"
        "    REFERENCES students(student_id) ON UPDATE CASCADE ON DELETE CASCADE,"
        "  course_id  TEXT NOT NULL"
        "    REFERENCES courses(course_id)  ON UPDATE CASCADE ON DELETE CASCADE,"
        "  PRIMARY KEY (student_id, course_id)"
        ");"
        "INSERT INTO admins (admin_id, password) "
        "  SELECT 'admin', 'admin' "
        "  WHERE NOT EXISTS (SELECT 1 FROM admins);";

    char* err = nullptr;
    if (sqlite3_exec(db, sql, nullptr, nullptr, &err) != SQLITE_OK) {
        error = err ? err : "Unknown error creating tables";
        sqlite3_free(err);
        sqlite3_close(db);
        return nullptr;
    }
    return db;
}

// --- Logins ------------------------------------------------------------------

inline bool verifyStudent(sqlite3* db, const std::string& id,
                          const std::string& password) {
    return detail::verify(db, "SELECT password FROM students WHERE student_id = ?;",
                          id, password);
}

inline bool verifyAdmin(sqlite3* db, const std::string& id,
                        const std::string& password) {
    return detail::verify(db, "SELECT password FROM admins WHERE admin_id = ?;",
                          id, password);
}

// --- Student credentials -----------------------------------------------------

inline std::vector<std::string> listStudents(sqlite3* db) {
    std::vector<std::string> ids;
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db, "SELECT student_id FROM students ORDER BY student_id;",
                           -1, &stmt, nullptr) != SQLITE_OK) {
        return ids;
    }

    while (sqlite3_step(stmt) == SQLITE_ROW) {
        const unsigned char* text = sqlite3_column_text(stmt, 0);
        if (text) ids.emplace_back(reinterpret_cast<const char*>(text));
    }

    sqlite3_finalize(stmt);
    return ids;
}

inline Result addStudent(sqlite3* db, const std::string& id,
                         const std::string& password, std::string& error) {
    return detail::run(db,
                       "INSERT INTO students (student_id, password) VALUES (?, ?);",
                       {id, password}, error);
}

inline Result changeStudentId(sqlite3* db, const std::string& oldId,
                              const std::string& newId, std::string& error) {
    Result r = detail::run(db,
                           "UPDATE students SET student_id = ? WHERE student_id = ?;",
                           {newId, oldId}, error);
    if (r == Result::Ok && sqlite3_changes(db) == 0) return Result::NotFound;
    return r;
}

inline Result changeStudentPassword(sqlite3* db, const std::string& id,
                                    const std::string& newPassword,
                                    std::string& error) {
    Result r = detail::run(db,
                           "UPDATE students SET password = ? WHERE student_id = ?;",
                           {newPassword, id}, error);
    if (r == Result::Ok && sqlite3_changes(db) == 0) return Result::NotFound;
    return r;
}

inline Result deleteStudent(sqlite3* db, const std::string& id, std::string& error) {
    Result r = detail::run(db, "DELETE FROM students WHERE student_id = ?;",
                           {id}, error);
    if (r == Result::Ok && sqlite3_changes(db) == 0) return Result::NotFound;
    return r;
}

}  // namespace Db