#include "schedule.h"

#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QVBoxLayout>

#include <string>

#include "db.h"

// The tables, the seat count, the time-clash check and the registration rules
// all live in common/db.h so the admin app and this file always agree.
// This file is only the two windows.

namespace {

// "CS101 | Introduction to Programming | Monday | 08:00-10:00"
QString courseLine(const Db::Course& course) {
    return QString("%1 | %2 | %3 | %4-%5")
        .arg(QString::fromStdString(course.id), QString::fromStdString(course.name),
             QString::fromStdString(course.day), QString::fromStdString(course.startTime),
             QString::fromStdString(course.endTime));
}

} // namespace

QWidget* createScheduleViewer(sqlite3* db) {
    auto* viewer = new QWidget;
    viewer->setAttribute(Qt::WA_DeleteOnClose);
    viewer->setWindowTitle("Schedule Viewer");

    auto* list = new QListWidget;
    auto* refreshButton = new QPushButton("Refresh Schedule");
    auto* closeButton = new QPushButton("Close");
    auto* status = new QLabel;

    auto* layout = new QVBoxLayout(viewer);
    layout->addWidget(new QLabel("Available course schedules:"));
    layout->addWidget(list);
    layout->addWidget(status);
    layout->addWidget(refreshButton);
    layout->addWidget(closeButton);

    auto refresh = [db, list, status]() {
        list->clear();

        const auto courses = Db::listCourses(db, "", Db::Order::ByTime);
        for (const auto& course : courses) {
            const QString availability = course.available() > 0
                ? QString("%1 seats available").arg(course.available())
                : QString("FULL");

            list->addItem(courseLine(course) + " | " + availability);
        }

        if (courses.empty())
            list->addItem("No courses are available.");
        status->clear();
    };

    QObject::connect(refreshButton, &QPushButton::clicked, viewer, refresh);
    QObject::connect(closeButton, &QPushButton::clicked,
                     viewer, &QWidget::close);

    refresh();
    viewer->resize(680, 420);
    return viewer;
}

QWidget* createScheduleBuilder(sqlite3* db, const QString& studentId) {
    auto* builder = new QWidget;
    builder->setAttribute(Qt::WA_DeleteOnClose);
    builder->setWindowTitle("Schedule Builder");

    auto* availableList = new QListWidget;
    auto* registeredList = new QListWidget;
    auto* addButton = new QPushButton("Register Selected Course");
    auto* refreshButton = new QPushButton("Refresh");
    auto* status = new QLabel;
    status->setWordWrap(true);
    auto* closeButton = new QPushButton("Close");

    auto* layout = new QVBoxLayout(builder);
    layout->addWidget(new QLabel("Available courses:"));
    layout->addWidget(availableList);
    layout->addWidget(addButton);
    layout->addWidget(new QLabel("My registered schedule:"));
    layout->addWidget(registeredList);
    layout->addWidget(refreshButton);
    layout->addWidget(status);
    layout->addWidget(closeButton);

    auto refresh = [db, studentId, availableList, registeredList, status]() {
        availableList->clear();
        registeredList->clear();

        const auto all = Db::listCourses(db, "", Db::Order::ByTime);
        const auto mine = Db::listRegistrations(db, studentId.toStdString());

        for (const auto& course : all) {
            bool alreadyRegistered = false;
            for (const auto& registered : mine) {
                if (registered.id == course.id) {
                    alreadyRegistered = true;
                    break;
                }
            }

            if (!alreadyRegistered && course.available() > 0) {
                auto* item = new QListWidgetItem(
                    courseLine(course) +
                        QString(" | %1 seats left").arg(course.available()),
                    availableList);
                item->setData(Qt::UserRole,
                              QString::fromStdString(course.id));
            }
        }

        for (const auto& course : mine)
            registeredList->addItem(courseLine(course));

        if (availableList->count() == 0)
            availableList->addItem("No other courses have available seats.");

        if (registeredList->count() == 0)
            registeredList->addItem("You have not registered for any courses.");

        status->clear();
    };

    QObject::connect(addButton, &QPushButton::clicked, builder,
        [db, studentId, availableList, status, refresh]() {
            auto* selected = availableList->currentItem();
            if (!selected || !selected->data(Qt::UserRole).isValid()) {
                status->setText("Select an available course first.");
                return;
            }

            const std::string courseId =
                selected->data(Qt::UserRole).toString().toStdString();
            std::string error;

            // Db::registerStudent checks: free seat, not already registered,
            // no time clash. It fills `error` with a message ready to show.
            const bool ok = Db::registerStudent(db, studentId.toStdString(),
                                                courseId, error) == Db::Result::Ok;

            refresh();   // clears the status line, so set the message after it
            status->setText(ok ? QString("Course registered successfully.")
                               : QString::fromStdString(error));
        });

    QObject::connect(refreshButton, &QPushButton::clicked,
                     builder, refresh);
    QObject::connect(closeButton, &QPushButton::clicked,
                     builder, &QWidget::close);

    refresh();
    builder->resize(720, 620);
    return builder;
}