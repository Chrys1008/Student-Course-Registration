#include "course_admin.h"

#include <QComboBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QTableWidget>
#include <QTime>
#include <QTimeEdit>
#include <QVBoxLayout>

#include "course_table.h"
#include "courses.h"
#include "db.h"

// --- Course manager: add / modify / remove courses -----------------------------

AdminPanel createCourseManagerPanel(sqlite3* db) {
    auto* root = new QWidget;

    // Left: search + course table
    auto* searchEdit = new QLineEdit;
    searchEdit->setPlaceholderText("Search by course ID or name");
    searchEdit->setClearButtonEnabled(true);
    auto* table = makeCourseTable();

    // Right: course form
    auto* idEdit = new QLineEdit;
    auto* nameEdit = new QLineEdit;
    auto* instructorEdit = new QLineEdit;
    auto* dayCombo = new QComboBox;
    dayCombo->addItems({"Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"});
    auto* startEdit = new QTimeEdit(QTime(9, 0));
    startEdit->setDisplayFormat("HH:mm");
    auto* endEdit = new QTimeEdit(QTime(10, 30));
    endEdit->setDisplayFormat("HH:mm");
    auto* capacitySpin = new QSpinBox;
    capacitySpin->setRange(0, 1000);
    capacitySpin->setValue(30);

    auto* addButton = new QPushButton("Add Course");
    auto* saveButton = new QPushButton("Save Changes");
    auto* deleteButton = new QPushButton("Delete");
    auto* newButton = new QPushButton("New / Clear");

    auto* status = new QLabel;
    status->setWordWrap(true);

    auto* form = new QFormLayout;
    form->addRow("Course ID:", idEdit);
    form->addRow("Name:", nameEdit);
    form->addRow("Instructor:", instructorEdit);
    form->addRow("Day:", dayCombo);
    form->addRow("Start:", startEdit);
    form->addRow("End:", endEdit);
    form->addRow("Capacity:", capacitySpin);

    auto* buttonRow = new QHBoxLayout;
    buttonRow->addWidget(addButton);
    buttonRow->addWidget(saveButton);
    auto* buttonRow2 = new QHBoxLayout;
    buttonRow2->addWidget(deleteButton);
    buttonRow2->addWidget(newButton);

    auto* formBox = new QGroupBox("Course details");
    auto* formLayout = new QVBoxLayout(formBox);
    formLayout->addLayout(form);
    formLayout->addLayout(buttonRow);
    formLayout->addLayout(buttonRow2);

    auto* rightColumn = new QVBoxLayout;
    rightColumn->addWidget(formBox);
    rightColumn->addWidget(status);
    rightColumn->addStretch();

    auto* leftColumn = new QVBoxLayout;
    leftColumn->addWidget(searchEdit);
    leftColumn->addWidget(table);

    auto* columns = new QHBoxLayout(root);
    columns->addLayout(leftColumn, 1);
    columns->addLayout(rightColumn);

    // --- Helpers ---------------------------------------------------------------

    auto showStatus = [status](const QString& text, bool good) {
        status->setStyleSheet(good ? "color: #2e7d32;" : "color: #c62828;");
        status->setText(text);
    };

    // Selected row -> "edit" mode (ID locked); no selection -> "add" mode.
    auto setEditing = [=](bool editing) {
        idEdit->setReadOnly(editing);
        addButton->setEnabled(!editing);
        saveButton->setEnabled(editing);
        deleteButton->setEnabled(editing);
    };

    auto clearForm = [=]() {
        idEdit->clear();
        nameEdit->clear();
        instructorEdit->clear();
        dayCombo->setCurrentIndex(0);
        startEdit->setTime(QTime(9, 0));
        endEdit->setTime(QTime(10, 30));
        capacitySpin->setValue(30);
    };

    auto loadForm = [=](const Courses::Course& c) {
        idEdit->setText(QString::fromStdString(c.id));
        nameEdit->setText(QString::fromStdString(c.name));
        instructorEdit->setText(QString::fromStdString(c.instructor));
        dayCombo->setCurrentText(QString::fromStdString(c.day));
        startEdit->setTime(QTime::fromString(QString::fromStdString(c.start), "HH:mm"));
        endEdit->setTime(QTime::fromString(QString::fromStdString(c.end), "HH:mm"));
        capacitySpin->setValue(c.capacity);
    };

    auto readForm = [=]() {
        Courses::Course c;
        c.id = idEdit->text().trimmed().toStdString();
        c.name = nameEdit->text().trimmed().toStdString();
        c.instructor = instructorEdit->text().trimmed().toStdString();
        c.day = dayCombo->currentText().toStdString();
        c.start = startEdit->time().toString("HH:mm").toStdString();
        c.end = endEdit->time().toString("HH:mm").toStdString();
        c.capacity = capacitySpin->value();
        return c;
    };

    // Returns an error message, or an empty string if the form is valid.
    auto validate = [](const Courses::Course& c) -> QString {
        if (c.id.empty() || c.name.empty()) return "Course ID and name are required.";
        if (c.end <= c.start) return "End time must be after start time.";
        return QString();
    };

    // Reloads the table (honouring the search box) and optionally re-selects an ID.
    auto refresh = [=](const QString& selectId = QString()) {
        fillCourseTable(table, Courses::list(db, searchEdit->text().trimmed().toStdString()));
        if (selectId.isEmpty()) return;
        for (int r = 0; r < table->rowCount(); ++r) {
            if (table->item(r, 0)->text() == selectId) {
                table->selectRow(r);
                break;
            }
        }
    };

    // --- Actions ---------------------------------------------------------------

    QObject::connect(table, &QTableWidget::itemSelectionChanged, root, [=]() {
        const QString id = selectedCourseId(table);
        Courses::Course c;
        if (!id.isEmpty() && Courses::get(db, id.toStdString(), c)) {
            loadForm(c);
            setEditing(true);
        } else {
            setEditing(false);
        }
    });

    QObject::connect(searchEdit, &QLineEdit::textChanged, root,
                     [=]() { refresh(selectedCourseId(table)); });

    QObject::connect(newButton, &QPushButton::clicked, root, [=]() {
        table->clearSelection();
        clearForm();
        setEditing(false);
        idEdit->setFocus();
    });

    QObject::connect(addButton, &QPushButton::clicked, root, [=]() {
        const Courses::Course c = readForm();
        const QString problem = validate(c);
        if (!problem.isEmpty()) {
            showStatus(problem, false);
            return;
        }

        std::string err;
        switch (Courses::add(db, c, err)) {
        case Db::Result::Ok:
            showStatus(QString("Course '%1' added.").arg(QString::fromStdString(c.id)), true);
            searchEdit->clear();
            refresh(QString::fromStdString(c.id));
            break;
        case Db::Result::Duplicate:
            showStatus(QString("A course with ID '%1' already exists.")
                           .arg(QString::fromStdString(c.id)),
                       false);
            break;
        case Db::Result::NotFound:
        case Db::Result::Error:
            showStatus(QString("Database error: %1").arg(QString::fromStdString(err)), false);
            break;
        }
    });

    QObject::connect(saveButton, &QPushButton::clicked, root, [=]() {
        const Courses::Course c = readForm();
        const QString problem = validate(c);
        if (!problem.isEmpty()) {
            showStatus(problem, false);
            return;
        }

        const QString id = QString::fromStdString(c.id);
        std::string err;
        switch (Courses::update(db, c, err)) {
        case Db::Result::Ok:
            showStatus(QString("Course '%1' updated.").arg(id), true);
            refresh(id);
            break;
        case Db::Result::NotFound:
            showStatus(QString("Course '%1' no longer exists.").arg(id), false);
            refresh();
            break;
        case Db::Result::Duplicate:
        case Db::Result::Error:
            showStatus(QString::fromStdString(err.empty() ? "Could not save the course." : err),
                       false);
            break;
        }
    });

    QObject::connect(deleteButton, &QPushButton::clicked, root, [=]() {
        const QString id = selectedCourseId(table);
        if (id.isEmpty()) return;

        Courses::Course c;
        const int enrolled = Courses::get(db, id.toStdString(), c) ? c.enrolled : 0;
        QString question = QString("Delete course '%1'?").arg(id);
        if (enrolled > 0) {
            question += QString(" It will also be removed from the schedules of %1 student(s).")
                            .arg(enrolled);
        }
        question += " This cannot be undone.";

        const auto answer = QMessageBox::question(root, "Delete Course", question,
                                                  QMessageBox::Yes | QMessageBox::No,
                                                  QMessageBox::No);
        if (answer != QMessageBox::Yes) return;

        std::string err;
        switch (Courses::remove(db, id.toStdString(), err)) {
        case Db::Result::Ok:
            showStatus(QString("Course '%1' deleted.").arg(id), true);
            clearForm();
            refresh();
            break;
        case Db::Result::NotFound:
            showStatus(QString("Course '%1' no longer exists.").arg(id), false);
            refresh();
            break;
        case Db::Result::Duplicate:
        case Db::Result::Error:
            showStatus(QString("Database error: %1").arg(QString::fromStdString(err)), false);
            break;
        }
    });

    setEditing(false);
    refresh();
    return {root, [=]() { refresh(selectedCourseId(table)); }};
}

// --- Schedule editor: modify a student's schedule ------------------------------

AdminPanel createScheduleEditorPanel(sqlite3* db) {
    auto* root = new QWidget;

    // Left: students
    auto* studentList = new QListWidget;

    // Right: the selected student's schedule + controls
    auto* title = new QLabel("Select a student.");
    auto* scheduleTable = makeCourseTable();
    auto* removeButton = new QPushButton("Remove Selected Course");
    auto* courseCombo = new QComboBox;
    courseCombo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    auto* addButton = new QPushButton("Add to Schedule");
    auto* status = new QLabel;
    status->setWordWrap(true);

    auto* addRow = new QHBoxLayout;
    addRow->addWidget(courseCombo, 1);
    addRow->addWidget(addButton);

    auto* leftColumn = new QVBoxLayout;
    leftColumn->addWidget(new QLabel("Students:"));
    leftColumn->addWidget(studentList);

    auto* rightColumn = new QVBoxLayout;
    rightColumn->addWidget(title);
    rightColumn->addWidget(scheduleTable, 1);
    rightColumn->addWidget(removeButton);
    rightColumn->addLayout(addRow);
    rightColumn->addWidget(status);

    auto* columns = new QHBoxLayout(root);
    columns->addLayout(leftColumn);
    columns->addLayout(rightColumn, 1);

    // --- Helpers ---------------------------------------------------------------

    auto showStatus = [status](const QString& text, bool good) {
        status->setStyleSheet(good ? "color: #2e7d32;" : "color: #c62828;");
        status->setText(text);
    };

    auto currentStudent = [studentList]() -> QString {
        auto* item = studentList->currentItem();
        return item ? item->text() : QString();
    };

    auto updateButtons = [=]() {
        const bool hasStudent = studentList->currentItem() != nullptr;
        addButton->setEnabled(hasStudent && courseCombo->count() > 0);
        courseCombo->setEnabled(hasStudent);
        removeButton->setEnabled(hasStudent && !selectedCourseId(scheduleTable).isEmpty());
    };

    // Reloads the schedule table and the "add course" choices for the selected student.
    auto loadSchedule = [=]() {
        const QString student = currentStudent();

        courseCombo->clear();
        for (const Courses::Course& c : Courses::list(db)) {
            courseCombo->addItem(
                QString("%1 - %2 (%3 %4-%5, %6/%7)")
                    .arg(QString::fromStdString(c.id), QString::fromStdString(c.name),
                         QString::fromStdString(c.day), QString::fromStdString(c.start),
                         QString::fromStdString(c.end))
                    .arg(c.enrolled)
                    .arg(c.capacity),
                QString::fromStdString(c.id));
        }

        if (student.isEmpty()) {
            title->setText("Select a student.");
            fillCourseTable(scheduleTable, {});
        } else {
            title->setText(QString("Schedule for '%1':").arg(student));
            fillCourseTable(scheduleTable, Courses::scheduleOf(db, student.toStdString()));
        }
        updateButtons();
    };

    // Reloads the student list and keeps the current selection if it still exists.
    auto refresh = [=]() {
        const QString keep = currentStudent();
        studentList->blockSignals(true);
        studentList->clear();
        for (const std::string& id : Db::listStudents(db)) {
            studentList->addItem(QString::fromStdString(id));
        }
        if (!keep.isEmpty()) {
            const auto matches = studentList->findItems(keep, Qt::MatchExactly);
            if (!matches.isEmpty()) studentList->setCurrentItem(matches.first());
        }
        studentList->blockSignals(false);
        loadSchedule();
    };

    // --- Actions ---------------------------------------------------------------

    QObject::connect(studentList, &QListWidget::currentItemChanged, root, [=]() {
        status->clear();
        loadSchedule();
    });

    QObject::connect(scheduleTable, &QTableWidget::itemSelectionChanged, root,
                     [=]() { updateButtons(); });

    QObject::connect(addButton, &QPushButton::clicked, root, [=]() {
        const QString student = currentStudent();
        const QString courseId = courseCombo->currentData().toString();
        if (student.isEmpty() || courseId.isEmpty()) return;

        std::string err;
        switch (Courses::enroll(db, student.toStdString(), courseId.toStdString(), err)) {
        case Courses::EnrollResult::Ok:
            showStatus(QString("Added %1 to %2's schedule.").arg(courseId, student), true);
            break;
        case Courses::EnrollResult::AlreadyEnrolled:
            showStatus(QString("%1 is already on %2's schedule.").arg(courseId, student), false);
            break;
        case Courses::EnrollResult::Full:
            showStatus(QString("%1 is full.").arg(courseId), false);
            break;
        case Courses::EnrollResult::Conflict:
            showStatus(QString("Time conflict with %1.").arg(QString::fromStdString(err)), false);
            break;
        case Courses::EnrollResult::StudentNotFound:
            showStatus(QString("Student '%1' no longer exists.").arg(student), false);
            refresh();
            return;
        case Courses::EnrollResult::CourseNotFound:
            showStatus(QString("Course '%1' no longer exists.").arg(courseId), false);
            break;
        case Courses::EnrollResult::Error:
            showStatus(QString("Database error: %1").arg(QString::fromStdString(err)), false);
            break;
        }
        loadSchedule();
    });

    QObject::connect(removeButton, &QPushButton::clicked, root, [=]() {
        const QString student = currentStudent();
        const QString courseId = selectedCourseId(scheduleTable);
        if (student.isEmpty() || courseId.isEmpty()) return;

        const auto answer = QMessageBox::question(
            root, "Remove Course",
            QString("Remove %1 from %2's schedule?").arg(courseId, student),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (answer != QMessageBox::Yes) return;

        std::string err;
        switch (Courses::drop(db, student.toStdString(), courseId.toStdString(), err)) {
        case Db::Result::Ok:
            showStatus(QString("Removed %1 from %2's schedule.").arg(courseId, student), true);
            break;
        case Db::Result::NotFound:
            showStatus(QString("%1 was not on %2's schedule.").arg(courseId, student), false);
            break;
        case Db::Result::Duplicate:
        case Db::Result::Error:
            showStatus(QString("Database error: %1").arg(QString::fromStdString(err)), false);
            break;
        }
        loadSchedule();
    });

    refresh();
    return {root, refresh};
}
