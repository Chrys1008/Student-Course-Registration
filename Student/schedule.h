#pragma once

#include <QString>
#include <QWidget>
#include "sqlite3.h"

// Schedule Viewer: displays all courses and available seats.
QWidget* createScheduleViewer(sqlite3* db);

// Schedule Builder: lets the logged-in student register for courses
// and view their own registered schedule.
QWidget* createScheduleBuilder(sqlite3* db, const QString& studentId);