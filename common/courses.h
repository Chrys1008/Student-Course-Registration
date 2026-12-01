#pragma once

// Course catalogue + enrollment (schedule) data layer.
// Tables are created in Db::open() (db.h). Everything here takes the same
// sqlite3* handle as the Db:: functions, so both apps share one database.

#include <string>
#include <vector>
#include "db.h"

namespace Courses {

struct Course {
    std::string id;
    std::string name;
    std::string instructor;
    std::string day;    // "Mon" .. "Sun"
    std::string start;  // "HH:MM"
    std::string end;    // "HH:MM"
    int capacity = 0;
    int enrolled = 0;   // filled in by the list/get queries
};

enum class EnrollResult {
    Ok,
    AlreadyEnrolled,
    Full,
    Conflict,         // overlaps another course; `error` names it
    StudentNotFound,
    CourseNotFound,
    Error
};

namespace detail {

// Every SELECT below returns these columns in this order.
inline const char* kSelect =
    "SELECT c.course_id, c.name, c.instructor, c.day, c.start_time, c.end_time,"
    "       c.capacity,"
    "       (SELECT COUNT(*) FROM enrollments e WHERE e.course_id = c.course_id) "
    "FROM courses c ";

inline std::string text(sqlite3_stmt* stmt, int col) {
    const unsigned char* t = sqlite3_column_text(stmt, col);
    return t ? reinterpret_cast<const char*>(t) : std::string();
}

inline Course readCourse(sqlite3_stmt* stmt) {
    Course c;
    c.id = text(stmt, 0);
    c.name = text(stmt, 1);
    c.instructor = text(stmt, 2);
    c.day = text(stmt, 3);
    c.start = text(stmt, 4);
    c.end = text(stmt, 5);
    c.capacity = sqlite3_column_int(stmt, 6);
    c.enrolled = sqlite3_column_int(stmt, 7);
    return c;
}

// Runs `sqlSuffix` appended to kSelect with text params bound in order.
inline std::vector<Course> query(sqlite3* db, const std::string& sqlSuffix,
                                 const std::vector<std::string>& params) {
    std::vector<Course> out;
    const std::string sql = std::string(kSelect) + sqlSuffix;
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db, sql.c_str(), -1, &stmt, nullptr) != SQLITE_OK) {
        return out;
    }
    for (size_t i = 0; i < params.size(); ++i) {
        sqlite3_bind_text(stmt, static_cast<int>(i) + 1, params[i].c_str(), -1,
                          SQLITE_TRANSIENT);
    }
    while (sqlite3_step(stmt) == SQLITE_ROW) out.push_back(readCourse(stmt));
    sqlite3_finalize(stmt);
    return out;
}

// Single integer result of a query with text params (-1 on failure).
inline int scalar(sqlite3* db, const char* sql,
                  const std::vector<std::string>& params) {
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) return -1;
    for (size_t i = 0; i < params.size(); ++i) {
        sqlite3_bind_text(stmt, static_cast<int>(i) + 1, params[i].c_str(), -1,
                          SQLITE_TRANSIENT);
    }
    int value = -1;
    if (sqlite3_step(stmt) == SQLITE_ROW) value = sqlite3_column_int(stmt, 0);
    sqlite3_finalize(stmt);
    return value;
}

}  // namespace detail

// --- Course list & search ------------------------------------------------------

// All courses ordered by ID. A non-empty `search` keeps only courses whose ID
// or name contains it (case-insensitive).
inline std::vector<Course> list(sqlite3* db, const std::string& search = "") {
    if (search.empty()) return detail::query(db, "ORDER BY c.course_id;", {});
    // Escape LIKE wildcards so "50%" or "_" search literally.
    std::string escaped;
    for (char ch : search) {
        if (ch == '%' || ch == '_' || ch == '\\') escaped += '\\';
        escaped += ch;
    }
    const std::string pattern = "%" + escaped + "%";
    return detail::query(db,
                         "WHERE c.course_id LIKE ?1 ESCAPE '\\' "
                         "   OR c.name      LIKE ?1 ESCAPE '\\' "
                         "ORDER BY c.course_id;",
                         {pattern});
}

// Returns true and fills `out` if the course exists.
inline bool get(sqlite3* db, const std::string& id, Course& out) {
    auto rows = detail::query(db, "WHERE c.course_id = ?;", {id});
    if (rows.empty()) return false;
    out = rows.front();
    return true;
}

// --- Admin: add / modify / remove ----------------------------------------------

inline Db::Result add(sqlite3* db, const Course& c, std::string& error) {
    return Db::detail::run(
        db,
        "INSERT INTO courses (course_id, name, instructor, day, start_time, "
        "end_time, capacity) VALUES (?, ?, ?, ?, ?, ?, ?);",
        {c.id, c.name, c.instructor, c.day, c.start, c.end,
         std::to_string(c.capacity)},
        error);
}

// Updates everything except the ID. Refuses to shrink capacity below the
// number of students already enrolled.
inline Db::Result update(sqlite3* db, const Course& c, std::string& error) {
    Course current;
    if (!get(db, c.id, current)) return Db::Result::NotFound;
    if (c.capacity < current.enrolled) {
        error = "Capacity cannot be lower than the " +
                std::to_string(current.enrolled) + " students already enrolled.";
        return Db::Result::Error;
    }
    Db::Result r = Db::detail::run(
        db,
        "UPDATE courses SET name = ?, instructor = ?, day = ?, start_time = ?, "
        "end_time = ?, capacity = ? WHERE course_id = ?;",
        {c.name, c.instructor, c.day, c.start, c.end,
         std::to_string(c.capacity), c.id},
        error);
    if (r == Db::Result::Duplicate) r = Db::Result::Error;  // CHECK failure
    return r;
}

// Also removes the course from every student's schedule (ON DELETE CASCADE).
inline Db::Result remove(sqlite3* db, const std::string& id, std::string& error) {
    Db::Result r = Db::detail::run(db, "DELETE FROM courses WHERE course_id = ?;",
                                   {id}, error);
    if (r == Db::Result::Ok && sqlite3_changes(db) == 0) return Db::Result::NotFound;
    return r;
}

// --- Schedules (enrollments) -----------------------------------------------------

inline std::vector<Course> scheduleOf(sqlite3* db, const std::string& studentId) {
    return detail::query(db,
                         "JOIN enrollments en ON en.course_id = c.course_id "
                         "WHERE en.student_id = ? "
                         "ORDER BY c.day, c.start_time;",
                         {studentId});
}

// Adds the course to the student's schedule after checking that the course
// has room and does not overlap anything already scheduled. Registration
// (student side) and schedule editing (admin side) should both call this.
inline EnrollResult enroll(sqlite3* db, const std::string& studentId,
                           const std::string& courseId, std::string& error) {
    if (detail::scalar(db, "SELECT COUNT(*) FROM students WHERE student_id = ?;",
                       {studentId}) != 1) {
        return EnrollResult::StudentNotFound;
    }
    Course course;
    if (!get(db, courseId, course)) return EnrollResult::CourseNotFound;

    if (detail::scalar(db,
                       "SELECT COUNT(*) FROM enrollments "
                       "WHERE student_id = ? AND course_id = ?;",
                       {studentId, courseId}) > 0) {
        return EnrollResult::AlreadyEnrolled;
    }
    if (course.enrolled >= course.capacity) return EnrollResult::Full;

    for (const Course& other : scheduleOf(db, studentId)) {
        if (other.day == course.day && other.start < course.end &&
            course.start < other.end) {
            error = other.id + " (" + other.name + ", " + other.start + "-" +
                    other.end + ")";
            return EnrollResult::Conflict;
        }
    }

    Db::Result r = Db::detail::run(
        db, "INSERT INTO enrollments (student_id, course_id) VALUES (?, ?);",
        {studentId, courseId}, error);
    return r == Db::Result::Ok ? EnrollResult::Ok : EnrollResult::Error;
}

inline Db::Result drop(sqlite3* db, const std::string& studentId,
                       const std::string& courseId, std::string& error) {
    Db::Result r = Db::detail::run(
        db, "DELETE FROM enrollments WHERE student_id = ? AND course_id = ?;",
        {studentId, courseId}, error);
    if (r == Db::Result::Ok && sqlite3_changes(db) == 0) return Db::Result::NotFound;
    return r;
}

}  // namespace Courses
