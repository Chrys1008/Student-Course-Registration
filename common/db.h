#pragma once

#include <string>
#include <vector>
#include "sqlite3.h"

// DB_PATH is defined by CMake (registration.db next to CMakeLists.txt), so
// Admin and Student always open the same file however they are launched.
//
// This file is the ONLY place that knows the table layout. Every window
// (admin tabs, course browser, schedule viewer/builder) goes through it, so
// they all see the same courses and the same registrations.

namespace Db {

enum class Result { Ok, Duplicate, NotFound, Error };

// One row of the courses table, plus how many students are registered.
struct Course {
    std::string id;          // e.g. "CS101" (primary key, cannot be changed)
    std::string name;
    std::string instructor;
    int credits = 3;
    std::string day;         // "Monday" ... "Sunday"
    std::string startTime;   // "HH:MM" (24-hour)
    std::string endTime;     // "HH:MM", always later than startTime
    int capacity = 30;
    int enrolled = 0;        // filled in by the queries, not stored in the table

    int available() const { return capacity - enrolled; }
};

// Order of the course lists: by course ID, or by weekday then start time.
enum class Order { ById, ByTime };

namespace detail {

// Columns every course query returns, in the order readCourse() expects.
constexpr const char* kCourseSelect =
    "SELECT c.course_id, c.course_name, c.instructor, c.credits, c.day, "
    "c.start_time, c.end_time, c.capacity, "
    "(SELECT COUNT(*) FROM registrations r WHERE r.course_id = c.course_id) "
    "FROM courses c ";

constexpr const char* kByTime =
    "CASE c.day WHEN 'Monday' THEN 1 WHEN 'Tuesday' THEN 2 "
    "WHEN 'Wednesday' THEN 3 WHEN 'Thursday' THEN 4 WHEN 'Friday' THEN 5 "
    "WHEN 'Saturday' THEN 6 WHEN 'Sunday' THEN 7 ELSE 8 END, "
    "c.start_time, c.course_id";

inline const char* orderClause(Order order) {
    return order == Order::ByTime ? kByTime : "c.course_id";
}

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

// Runs a query that returns one number (for example SELECT COUNT(*) ...).
inline bool scalarInt(sqlite3* db, const char* sql,
                      const std::vector<std::string>& params, int& value) {
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        return false;
    }
    for (size_t i = 0; i < params.size(); ++i) {
        sqlite3_bind_text(stmt, static_cast<int>(i) + 1, params[i].c_str(), -1,
                          SQLITE_TRANSIENT);
    }
    const bool ok = sqlite3_step(stmt) == SQLITE_ROW;
    if (ok) value = sqlite3_column_int(stmt, 0);
    sqlite3_finalize(stmt);
    return ok;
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

// Text of column `col` in the current row ("" for NULL).
inline std::string columnText(sqlite3_stmt* stmt, int col) {
    const unsigned char* text = sqlite3_column_text(stmt, col);
    return text ? std::string(reinterpret_cast<const char*>(text)) : std::string();
}

// Reads a row shaped like kCourseSelect.
inline Course readCourse(sqlite3_stmt* stmt) {
    Course c;
    c.id = columnText(stmt, 0);
    c.name = columnText(stmt, 1);
    c.instructor = columnText(stmt, 2);
    c.credits = sqlite3_column_int(stmt, 3);
    c.day = columnText(stmt, 4);
    c.startTime = columnText(stmt, 5);
    c.endTime = columnText(stmt, 6);
    c.capacity = sqlite3_column_int(stmt, 7);
    c.enrolled = sqlite3_column_int(stmt, 8);
    return c;
}

// Runs a course query (kCourseSelect + more), binding at most one text parameter.
inline std::vector<Course> selectCourses(sqlite3* db, const std::string& sql,
                                         const std::string* param) {
    std::vector<Course> courses;
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db, sql.c_str(), -1, &stmt, nullptr) != SQLITE_OK) {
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

// BEGIN IMMEDIATE ... COMMIT. If it goes out of scope without commit() it
// rolls back, so an early return never leaves a half-finished change.
// Used so two apps can't both grab the last seat of a course.
class Transaction {
public:
    explicit Transaction(sqlite3* db) : db_(db) {
        ok_ = sqlite3_exec(db_, "BEGIN IMMEDIATE;", nullptr, nullptr, nullptr) == SQLITE_OK;
    }
    ~Transaction() {
        if (ok_ && !done_) sqlite3_exec(db_, "ROLLBACK;", nullptr, nullptr, nullptr);
    }
    Transaction(const Transaction&) = delete;
    Transaction& operator=(const Transaction&) = delete;

    bool started() const { return ok_; }
    bool commit() {
        done_ = true;
        return sqlite3_exec(db_, "COMMIT;", nullptr, nullptr, nullptr) == SQLITE_OK;
    }

private:
    sqlite3* db_;
    bool ok_ = false;
    bool done_ = false;
};

}  // namespace detail

// Opens the database and creates the tables if needed. The default admin
// account (admin / admin) is added only while the admins table is empty, and
// a few sample courses only while the courses table is empty.
// Returns nullptr on failure and fills `error`.
inline sqlite3* open(std::string& error) {
    sqlite3* db = nullptr;
    if (sqlite3_open(DB_PATH, &db) != SQLITE_OK) {
        error = sqlite3_errmsg(db);
        sqlite3_close(db);
        return nullptr;
    }

    // If the other app is writing, wait up to 3 s instead of failing at once.
    sqlite3_busy_timeout(db, 3000);

    // foreign_keys must be switched on for every connection. With it on,
    // deleting a student or course also removes their registrations, and
    // changing a student ID keeps their registrations attached.
    const char* schema =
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
        "  course_id   TEXT PRIMARY KEY,"
        "  course_name TEXT NOT NULL,"
        "  instructor  TEXT NOT NULL DEFAULT '',"
        "  credits     INTEGER NOT NULL DEFAULT 3,"
        "  day         TEXT NOT NULL,"
        "  start_time  TEXT NOT NULL,"
        "  end_time    TEXT NOT NULL,"
        "  capacity    INTEGER NOT NULL CHECK (capacity > 0),"
        "  CHECK (end_time > start_time)"
        ");"
        "CREATE TABLE IF NOT EXISTS registrations ("
        "  student_id TEXT NOT NULL"
        "    REFERENCES students(student_id) ON UPDATE CASCADE ON DELETE CASCADE,"
        "  course_id  TEXT NOT NULL"
        "    REFERENCES courses(course_id)   ON UPDATE CASCADE ON DELETE CASCADE,"
        "  PRIMARY KEY (student_id, course_id)"
        ");";

    char* err = nullptr;
    if (sqlite3_exec(db, schema, nullptr, nullptr, &err) != SQLITE_OK) {
        error = err ? err : "Unknown error creating tables";
        sqlite3_free(err);
        sqlite3_close(db);
        return nullptr;
    }

    // CREATE TABLE IF NOT EXISTS leaves an old table untouched. Earlier
    // versions used a different `courses` layout, so check this one is current
    // and say so clearly instead of failing later with empty screens.
    sqlite3_stmt* probe = nullptr;
    const int probeRc = sqlite3_prepare_v2(
        db,
        "SELECT course_id, course_name, instructor, credits, day, start_time, "
        "end_time, capacity FROM courses LIMIT 0;",
        -1, &probe, nullptr);
    sqlite3_finalize(probe);
    if (probeRc != SQLITE_OK) {
        error =
            "registration.db was created by an older version of this program "
            "and has a different course layout.\n\n"
            "Close both apps, delete the file registration.db (it only holds "
            "test data) and start again - it will be recreated.";
        sqlite3_close(db);
        return nullptr;
    }

    const char* seed =
        "INSERT INTO admins (admin_id, password) "
        "  SELECT 'admin', 'admin' "
        "  WHERE NOT EXISTS (SELECT 1 FROM admins);"
        // Sample courses, only while there are no courses at all.
        // Delete this statement if you do not want them.
        "INSERT INTO courses "
        "  (course_id, course_name, day, start_time, end_time, capacity) "
        "  SELECT * FROM (VALUES "
        "    ('CS101', 'Introduction to Programming', 'Monday',    '08:00', '10:00', 30),"
        "    ('CS102', 'Object-Oriented Programming', 'Monday',    '10:00', '12:00', 20),"
        "    ('MA101', 'Mathematics',                 'Tuesday',   '10:00', '12:00', 25),"
        "    ('DB101', 'Database Systems',            'Wednesday', '13:00', '15:00', 25),"
        "    ('EN101', 'Academic English',            'Thursday',  '09:00', '11:00', 30)"
        "  ) WHERE NOT EXISTS (SELECT 1 FROM courses);";

    if (sqlite3_exec(db, seed, nullptr, nullptr, &err) != SQLITE_OK) {
        error = err ? err : "Unknown error adding starting data";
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

// All courses. A non-empty `idFilter` keeps only courses whose ID contains
// that text (case-insensitive), so "cs1" finds CS101 and CS150.
inline std::vector<Course> listCourses(sqlite3* db, const std::string& idFilter = "",
                                       Order order = Order::ById) {
    // Escape LIKE wildcards so a search for "_" or "%" is matched literally.
    std::string pattern = "%";
    for (char ch : idFilter) {
        if (ch == '%' || ch == '_' || ch == '\\') pattern += '\\';
        pattern += ch;
    }
    pattern += '%';

    const std::string sql = std::string(detail::kCourseSelect) +
                            "WHERE c.course_id LIKE ? ESCAPE '\\' ORDER BY " +
                            detail::orderClause(order) + ";";
    return detail::selectCourses(db, sql, &pattern);
}

// Looks up one course by its exact ID. Returns false if there is none.
inline bool getCourse(sqlite3* db, const std::string& id, Course& out) {
    const std::string sql =
        std::string(detail::kCourseSelect) + "WHERE c.course_id = ?;";
    const std::vector<Course> found = detail::selectCourses(db, sql, &id);
    if (found.empty()) return false;
    out = found.front();
    return true;
}

inline Result addCourse(sqlite3* db, const Course& c, std::string& error) {
    return detail::run(db,
                       "INSERT INTO courses (course_id, course_name, instructor, credits, "
                       "day, start_time, end_time, capacity) "
                       "VALUES (?, ?, ?, ?, ?, ?, ?, ?);",
                       {c.id, c.name, c.instructor, std::to_string(c.credits), c.day,
                        c.startTime, c.endTime, std::to_string(c.capacity)},
                       error);
}

// Updates everything except the ID, which identifies the course. Refuses a
// capacity lower than the number of students already registered.
inline Result updateCourse(sqlite3* db, const Course& c, std::string& error) {
    int registered = 0;
    detail::scalarInt(db, "SELECT COUNT(*) FROM registrations WHERE course_id = ?;",
                      {c.id}, registered);
    if (c.capacity < registered) {
        error = "Capacity can't be lower than the " + std::to_string(registered) +
                " student(s) already registered.";
        return Result::Error;
    }

    Result r = detail::run(db,
                           "UPDATE courses SET course_name = ?, instructor = ?, credits = ?, "
                           "day = ?, start_time = ?, end_time = ?, capacity = ? "
                           "WHERE course_id = ?;",
                           {c.name, c.instructor, std::to_string(c.credits), c.day,
                            c.startTime, c.endTime, std::to_string(c.capacity), c.id},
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

// --- Student schedules (registrations) ---------------------------------------

// The courses on one student's schedule.
inline std::vector<Course> listRegistrations(sqlite3* db, const std::string& studentId,
                                             Order order = Order::ByTime) {
    const std::string sql =
        std::string(detail::kCourseSelect) +
        "JOIN registrations mine ON mine.course_id = c.course_id "
        "WHERE mine.student_id = ? ORDER BY " + detail::orderClause(order) + ";";
    return detail::selectCourses(db, sql, &studentId);
}

// Puts a course on a student's schedule. The student app and the admin app
// both use this, so the same rules apply everywhere:
//   - the course must exist and have a free seat
//   - the student must not already have it
//   - it must not overlap another course the student has (same day)
// On anything but Ok, `error` holds a message that is ready to show.
inline Result registerStudent(sqlite3* db, const std::string& studentId,
                              const std::string& courseId, std::string& error) {
    detail::Transaction tx(db);
    if (!tx.started()) {
        error = sqlite3_errmsg(db);
        return Result::Error;
    }

    Course course;
    if (!getCourse(db, courseId, course)) {
        error = "Course not found.";
        return Result::NotFound;
    }

    int count = 0;
    if (!detail::scalarInt(db,
                           "SELECT COUNT(*) FROM registrations "
                           "WHERE student_id = ? AND course_id = ?;",
                           {studentId, courseId}, count)) {
        error = sqlite3_errmsg(db);
        return Result::Error;
    }
    if (count > 0) {
        error = "Already registered for this course.";
        return Result::Duplicate;
    }

    if (course.enrolled >= course.capacity) {
        error = "This course is full.";
        return Result::Error;
    }

    // Two courses overlap if they are on the same day and each one starts
    // before the other ends.
    if (!detail::scalarInt(db,
                           "SELECT COUNT(*) FROM registrations r "
                           "JOIN courses c ON c.course_id = r.course_id "
                           "WHERE r.student_id = ? AND c.day = ? "
                           "AND ? < c.end_time AND ? > c.start_time;",
                           {studentId, course.day, course.startTime, course.endTime},
                           count)) {
        error = sqlite3_errmsg(db);
        return Result::Error;
    }
    if (count > 0) {
        error = "This course overlaps with another course in the schedule.";
        return Result::Error;
    }

    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db,
                           "INSERT INTO registrations (student_id, course_id) VALUES (?, ?);",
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
    } else if (rc == SQLITE_CONSTRAINT &&
               sqlite3_extended_errcode(db) == SQLITE_CONSTRAINT_FOREIGNKEY) {
        error = "Student not found.";
        result = Result::NotFound;
    } else {
        error = sqlite3_errmsg(db);
    }
    sqlite3_finalize(stmt);

    if (result == Result::Ok && !tx.commit()) {
        error = sqlite3_errmsg(db);
        return Result::Error;
    }
    return result;
}

inline Result unregisterStudent(sqlite3* db, const std::string& studentId,
                                const std::string& courseId, std::string& error) {
    Result r = detail::run(db,
                           "DELETE FROM registrations WHERE student_id = ? AND course_id = ?;",
                           {studentId, courseId}, error);
    if (r == Result::Ok && sqlite3_changes(db) == 0) return Result::NotFound;
    return r;
}

}  // namespace Db