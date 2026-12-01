#pragma once

#include <QWidget>
#include <functional>

#include "sqlite3.h"

// A tab for the admin window. `refresh` reloads its data from the database;
// call it when the tab is shown, since other tabs can change the same data.
struct AdminPanel {
    QWidget* widget;
    std::function<void()> refresh;
};

// Add / modify / remove courses.
AdminPanel createCourseManagerPanel(sqlite3* db);

// Pick a student, then add or remove courses on their schedule.
AdminPanel createScheduleEditorPanel(sqlite3* db);
