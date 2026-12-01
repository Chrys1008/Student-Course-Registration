#pragma once

#include <QString>
#include <QWidget>
#include <functional>

#include "sqlite3.h"

// "Course List" tab: every course with a search box (course ID or name).
//
// `onCourseActivated` (optional) is called with the course ID when the student
// double-clicks a row. Course registration can use it, e.g.
//     createCourseBrowser(db, [&](const QString& id) { /* register id */ });
QWidget* createCourseBrowser(sqlite3* db,
                             std::function<void(const QString&)> onCourseActivated = {});
