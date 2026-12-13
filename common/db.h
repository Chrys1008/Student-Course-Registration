#pragma once

#include <string>
#include <vector>
#include "sqlite3.h"

// DB_PATH is defined by CMake (registration.db next to CMakeLists.txt), so
// Admin and Student always open the same file however they are launched.

namespace Db {

enum class Result { Ok, Duplicate, NotFound, Error };

struct Course {
    std::string id;           // e.g. "CS101" (primary key, cannot be changed)
    std::string title;
    std::string instructor;
    int credits = 3;
    std::string meetingTime;  // free text, e.g. "Mon 09:00-10:30"
};

namespace detail {

// Prepares `sql`, binds the text parameters in order, runs it once and maps
// the outcome to a Result. A primary-key clash is reported as Duplicate.
inline Result run(sqlite3* db, const char* sql, const std::vector<std::string>& params, std::string& error) {
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        error = sqlite3_errmsg(db);
        return Result::Error;
    }

    for (size_t i = 0; i < params.size(); ++i) {
        sqlite3_bind_text(stmt, static_cast<int>(i) + 1, params[i].c_str(), -1, SQLITE_TRANSIENT); // SQLITE_TRANSIENT copies the statement in its own memory, so we can safely free the string after sqlite3_step() returns.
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
inline bool verify(sqlite3* db, const char* sql, const std::string& id, const std::string& password) {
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

// line 72 - 109 new changes

// Text of column `col` in the current row ("" for NULL).
inline std::string columnText(sqlite3_stmt* stmt, int col) {
    const unsigned char* text = sqlite3_column_text(stmt, col);
    return text ? std::string(reinterpret_cast<const char*>(text)) : std::string();
}

// Reads a row shaped (course_id, title, instructor, credits, meeting_time).
inline Course readCourse(sqlite3_stmt* stmt) {
    Course c;
    c.id = columnText(stmt, 0);
    c.title = columnText(stmt, 1);
    c.instructor = columnText(stmt, 2);
    c.credits = sqlite3_column_int(stmt, 3);
    c.meetingTime = columnText(stmt, 4);
    return c;
}

// Runs a SELECT that returns course rows, binding at most one text parameter.
inline std::vector<Course> selectCourses(sqlite3* db, const char* sql,
                                         const std::string* param) {
    std::vector<Course> courses;
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        return courses;
    }
    if (param) {
        sqlite3_bind_text(stmt, 1, param->c_str(), -1, SQLITE_TRANSIENT);
    }
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        courses.push_back(readCourse(stmt));
    }
    sqlite3_finalize(stmt);
    return courses;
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

    // foreign_keys must be switched on for every connection. With it on,
    // deleting a student or course also removes their enrollments, and
    // changing a student ID keeps their enrollments attached.
    const char* sql =
        "PRAGMA foreign_keys = ON;"
        "CREATE TABLE IF NOT EXISTS students ("
        "  student_id TEXT PRIMARY KEY,"
        "  password   TEXT NOT NULL"
        ");"
        "CREATE TABLE IF NOT EXISTS admins ("
        "  admin_id TEXT PRIMARY KEY,"
        "  password TEXT NOT NULL"
        ");"
        "CREATE TABLE IF NOT EXISTS courses ("
        "  course_id    TEXT PRIMARY KEY,"
        "  title        TEXT NOT NULL,"
        "  instructor   TEXT NOT NULL DEFAULT '',"
        "  credits      INTEGER NOT NULL DEFAULT 3,"
        "  meeting_time TEXT NOT NULL DEFAULT ''"
        ");"
        "CREATE TABLE IF NOT EXISTS enrollments ("
        "  student_id TEXT NOT NULL"
        "    REFERENCES students(student_id) ON UPDATE CASCADE ON DELETE CASCADE,"
        "  course_id  TEXT NOT NULL"
        "    REFERENCES courses(course_id)   ON UPDATE CASCADE ON DELETE CASCADE,"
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

inline bool verifyAdmin(sqlite3* db, const std::string& id, const std::string& password) {
    return detail::verify(db, "SELECT password FROM admins WHERE admin_id = ?;", id, password);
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


// --- Courses -----------------------------------------------------------------

// line 230 - 329 new changes

// All courses ordered by ID. A non-empty `idFilter` keeps only courses whose
// ID contains that text (case-insensitive), so "cs1" finds CS101 and CS150.
inline std::vector<Course> listCourses(sqlite3* db, const std::string& idFilter = "") {
    // Escape LIKE wildcards so a search for "_" or "%" is matched literally.
    std::string pattern = "%";
    for (char ch : idFilter) {
        if (ch == '%' || ch == '_' || ch == '\\') pattern += '\\';
        pattern += ch;
    }
    pattern += '%';

    return detail::selectCourses(
        db,
        "SELECT course_id, title, instructor, credits, meeting_time "
        "FROM courses WHERE course_id LIKE ? ESCAPE '\\' ORDER BY course_id;",
        &pattern);
}

inline Result addCourse(sqlite3* db, const Course& c, std::string& error) {
    return detail::run(db,
                       "INSERT INTO courses (course_id, title, instructor, credits, meeting_time) "
                       "VALUES (?, ?, ?, ?, ?);",
                       {c.id, c.title, c.instructor, std::to_string(c.credits),
                        c.meetingTime},
                       error);
}

// Updates everything except the ID, which identifies the course.
inline Result updateCourse(sqlite3* db, const Course& c, std::string& error) {
    Result r = detail::run(db,
                           "UPDATE courses SET title = ?, instructor = ?, credits = ?, "
                           "meeting_time = ? WHERE course_id = ?;",
                           {c.title, c.instructor, std::to_string(c.credits),
                            c.meetingTime, c.id},
                           error);
    if (r == Result::Ok && sqlite3_changes(db) == 0) return Result::NotFound;
    return r;
}

// Also removes the course from every student's schedule.
inline Result deleteCourse(sqlite3* db, const std::string& id, std::string& error) {
    Result r = detail::run(db, "DELETE FROM courses WHERE course_id = ?;", {id}, error);
    if (r == Result::Ok && sqlite3_changes(db) == 0) return Result::NotFound;
    return r;
}

// --- Student schedules (enrollments) -----------------------------------------

// The courses on one student's schedule, ordered by course ID.
inline std::vector<Course> listEnrollments(sqlite3* db, const std::string& studentId) {
    return detail::selectCourses(
        db,
        "SELECT c.course_id, c.title, c.instructor, c.credits, c.meeting_time "
        "FROM enrollments e JOIN courses c ON c.course_id = e.course_id "
        "WHERE e.student_id = ? ORDER BY c.course_id;",
        &studentId);
}

// Duplicate = already on the schedule; NotFound = the student or course no
// longer exists.
inline Result addEnrollment(sqlite3* db, const std::string& studentId,
                            const std::string& courseId, std::string& error) {
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db,
                           "INSERT INTO enrollments (student_id, course_id) VALUES (?, ?);",
                           -1, &stmt, nullptr) != SQLITE_OK) {
        error = sqlite3_errmsg(db);
        return Result::Error;
    }
    sqlite3_bind_text(stmt, 1, studentId.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, courseId.c_str(), -1, SQLITE_TRANSIENT);

    const int rc = sqlite3_step(stmt);
    Result result = Result::Error;
    if (rc == SQLITE_DONE) {
        result = Result::Ok;
    } else if (rc == SQLITE_CONSTRAINT) {
        result = sqlite3_extended_errcode(db) == SQLITE_CONSTRAINT_FOREIGNKEY
                     ? Result::NotFound
                     : Result::Duplicate;
    } else {
        error = sqlite3_errmsg(db);
    }

    sqlite3_finalize(stmt);
    return result;
}

inline Result removeEnrollment(sqlite3* db, const std::string& studentId,
                               const std::string& courseId, std::string& error) {
    Result r = detail::run(db,
                           "DELETE FROM enrollments WHERE student_id = ? AND course_id = ?;",
                           {studentId, courseId}, error);
    if (r == Result::Ok && sqlite3_changes(db) == 0) return Result::NotFound;
    return r;
}

}  // namespace Db