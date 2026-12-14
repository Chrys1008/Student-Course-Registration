#include <QApplication>
#include <QComboBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QShowEvent>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStringList>
#include <QTabWidget>
#include <QTableWidget>
#include <QTime>
#include <QTimeEdit>
#include <QVariant>
#include <QVBoxLayout>
#include <QWidget>

#include <functional>

#include "db.h"

// --- Tab 1: manage student credentials ---------------------------------------

static QWidget* createManagerWindow(sqlite3* db) {
    auto* window = new QWidget;
    window->setAttribute(Qt::WA_DeleteOnClose);
    window->setWindowTitle("Admin - Student Credentials");

    // Left: list of student IDs (passwords are never displayed)
    auto* list = new QListWidget;

    // Right: add a new student
    auto* idEdit = new QLineEdit;
    idEdit->setPlaceholderText("Student ID");
    auto* passwordEdit = new QLineEdit;
    passwordEdit->setPlaceholderText("Password");
    auto* addButton = new QPushButton("Add Student");

    // Right: actions on the selected student
    auto* changeIdButton = new QPushButton("Change ID...");
    auto* changePasswordButton = new QPushButton("Change Password...");
    auto* deleteButton = new QPushButton("Delete");

    auto* status = new QLabel;
    status->setWordWrap(true);

    auto* addForm = new QFormLayout;
    addForm->addRow("Student ID:", idEdit);
    addForm->addRow("Password:", passwordEdit);
    auto* addBox = new QGroupBox("Add student");
    auto* addLayout = new QVBoxLayout(addBox);
    addLayout->addLayout(addForm);
    addLayout->addWidget(addButton);

    auto* editBox = new QGroupBox("Selected student");
    auto* editLayout = new QVBoxLayout(editBox);
    editLayout->addWidget(changeIdButton);
    editLayout->addWidget(changePasswordButton);
    editLayout->addWidget(deleteButton);

    auto* rightColumn = new QVBoxLayout;
    rightColumn->addWidget(addBox);
    rightColumn->addWidget(editBox);
    rightColumn->addStretch();

    auto* leftColumn = new QVBoxLayout;
    leftColumn->addWidget(new QLabel("Student logins:"));
    leftColumn->addWidget(list);

    auto* columns = new QHBoxLayout;
    columns->addLayout(leftColumn, 1);
    columns->addLayout(rightColumn);

    auto* root = new QVBoxLayout(window);
    root->addLayout(columns);
    root->addWidget(status);

    // --- Helpers ---------------------------------------------------------------

    auto showStatus = [status](const QString& text, bool good) {
        status->setStyleSheet(good ? "color: #2e7d32;" : "color: #c62828;");
        status->setText(text);
    };

    auto currentId = [list]() -> QString {
        auto* item = list->currentItem();
        return item ? item->text() : QString();
    };

    auto updateButtons = [=]() {
        const bool hasSelection = list->currentItem() != nullptr;
        changeIdButton->setEnabled(hasSelection);
        changePasswordButton->setEnabled(hasSelection);
        deleteButton->setEnabled(hasSelection);
    };

    // Reloads the list from the database and optionally re-selects an ID.
    auto refresh = [=](const QString& selectId = QString()) {
        list->clear();
        for (const std::string& id : Db::listStudents(db)) {
            list->addItem(QString::fromStdString(id));
        }
        if (!selectId.isEmpty()) {
            const auto matches = list->findItems(selectId, Qt::MatchExactly);
            if (!matches.isEmpty()) list->setCurrentItem(matches.first());
        }
        updateButtons();
    };

    // --- Actions ---------------------------------------------------------------

    QObject::connect(list, &QListWidget::currentItemChanged, window,
                     [=]() { updateButtons(); });

    QObject::connect(addButton, &QPushButton::clicked, window, [=]() {
        const QString id = idEdit->text().trimmed();
        const QString password = passwordEdit->text();

        if (id.isEmpty() || password.isEmpty()) {
            showStatus("Student ID and password are required.", false);
            return;
        }

        std::string err;
        switch (Db::addStudent(db, id.toStdString(), password.toStdString(), err)) {
        case Db::Result::Ok:
            showStatus(QString("Student '%1' added.").arg(id), true);
            idEdit->clear();
            passwordEdit->clear();
            refresh(id);
            idEdit->setFocus();
            break;
        case Db::Result::Duplicate:
            showStatus(QString("A student with ID '%1' already exists.").arg(id), false);
            break;
        case Db::Result::NotFound:
        case Db::Result::Error:
            showStatus(QString("Database error: %1").arg(QString::fromStdString(err)), false);
            break;
        }
    });

    QObject::connect(changeIdButton, &QPushButton::clicked, window, [=]() {
        const QString oldId = currentId();
        if (oldId.isEmpty()) return;

        bool ok = false;
        const QString newId =
            QInputDialog::getText(window, "Change Student ID",
                                  QString("New ID for '%1':").arg(oldId),
                                  QLineEdit::Normal, oldId, &ok)
                .trimmed();
        if (!ok || newId == oldId) return;
        if (newId.isEmpty()) {
            showStatus("Student ID cannot be empty.", false);
            return;
        }

        std::string err;
        switch (Db::changeStudentId(db, oldId.toStdString(), newId.toStdString(), err)) {
        case Db::Result::Ok:
            showStatus(QString("ID changed from '%1' to '%2'.").arg(oldId, newId), true);
            refresh(newId);
            break;
        case Db::Result::Duplicate:
            showStatus(QString("A student with ID '%1' already exists.").arg(newId), false);
            break;
        case Db::Result::NotFound:
            showStatus(QString("Student '%1' no longer exists.").arg(oldId), false);
            refresh();
            break;
        case Db::Result::Error:
            showStatus(QString("Database error: %1").arg(QString::fromStdString(err)), false);
            break;
        }
    });

    QObject::connect(changePasswordButton, &QPushButton::clicked, window, [=]() {
        const QString id = currentId();
        if (id.isEmpty()) return;

        bool ok = false;
        const QString newPassword =
            QInputDialog::getText(window, "Change Password",
                                  QString("New password for '%1':").arg(id),
                                  QLineEdit::Password, QString(), &ok);
        if (!ok) return;
        if (newPassword.isEmpty()) {
            showStatus("Password cannot be empty.", false);
            return;
        }

        std::string err;
        switch (Db::changeStudentPassword(db, id.toStdString(), newPassword.toStdString(), err)) {
        case Db::Result::Ok:
            showStatus(QString("Password changed for '%1'.").arg(id), true);
            break;
        case Db::Result::NotFound:
            showStatus(QString("Student '%1' no longer exists.").arg(id), false);
            refresh();
            break;
        case Db::Result::Duplicate:
        case Db::Result::Error:
            showStatus(QString("Database error: %1").arg(QString::fromStdString(err)), false);
            break;
        }
    });

    QObject::connect(deleteButton, &QPushButton::clicked, window, [=]() {
        const QString id = currentId();
        if (id.isEmpty()) return;

        const auto answer = QMessageBox::question(
            window, "Delete Student",
            QString("Delete the login for '%1'? This cannot be undone.").arg(id),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (answer != QMessageBox::Yes) return;

        std::string err;
        switch (Db::deleteStudent(db, id.toStdString(), err)) {
        case Db::Result::Ok:
            showStatus(QString("Student '%1' deleted.").arg(id), true);
            refresh();
            break;
        case Db::Result::NotFound:
            showStatus(QString("Student '%1' no longer exists.").arg(id), false);
            refresh();
            break;
        case Db::Result::Duplicate:
        case Db::Result::Error:
            showStatus(QString("Database error: %1").arg(QString::fromStdString(err)), false);
            break;
        }
    });

    // Enter in the ID box jumps to password; Enter in password adds the student.
    QObject::connect(idEdit, &QLineEdit::returnPressed, window,
                     [passwordEdit]() { passwordEdit->setFocus(); });
    QObject::connect(passwordEdit, &QLineEdit::returnPressed, addButton,
                     &QPushButton::click);

    refresh();
    window->resize(560, 380);
    return window;
}

// --- Helpers for the course and schedule tabs --------------------------------

// A plain QWidget that runs a callback every time it becomes visible, so a tab
// can reload its data when the admin switches to it. (No Q_OBJECT needed.)
class RefreshOnShow : public QWidget {
public:
    std::function<void()> onShow;

protected:
    void showEvent(QShowEvent* event) override {
        QWidget::showEvent(event);
        if (onShow) onShow();
    }
};

// "CS101 - Intro to Programming (Monday 08:00-10:00)"
static QString courseLine(const Db::Course& c) {
    return QString("%1 - %2 (%3 %4-%5)")
        .arg(QString::fromStdString(c.id), QString::fromStdString(c.name),
             QString::fromStdString(c.day), QString::fromStdString(c.startTime),
             QString::fromStdString(c.endTime));
}

// The same, plus seats: "CS101 - Intro (Monday 08:00-10:00, 12 of 30 seats left)"
static QString courseSummary(const Db::Course& c) {
    return QString("%1 - %2 (%3 %4-%5, %6 of %7 seats left)")
        .arg(QString::fromStdString(c.id), QString::fromStdString(c.name),
             QString::fromStdString(c.day), QString::fromStdString(c.startTime),
             QString::fromStdString(c.endTime), QString::number(c.available()),
             QString::number(c.capacity));
}

// --- Tab 2: add / modify / remove courses -------------------------------------

static QWidget* createCourseManagerPanel(sqlite3* db) {
    auto* panel = new QWidget;

    // Left: every course
    auto* table = new QTableWidget(0, 7);
    table->setHorizontalHeaderLabels({"Course ID", "Name", "Instructor", "Credits",
                                      "Day", "Time", "Seats taken"});
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->verticalHeader()->setVisible(false);
    table->horizontalHeader()->setStretchLastSection(true);

    // Right: the form
    auto* idEdit = new QLineEdit;
    idEdit->setPlaceholderText("e.g. CS101");
    auto* nameEdit = new QLineEdit;
    auto* instructorEdit = new QLineEdit;
    auto* creditsSpin = new QSpinBox;
    creditsSpin->setRange(0, 12);
    creditsSpin->setValue(3);
    auto* dayCombo = new QComboBox;
    dayCombo->addItems({"Monday", "Tuesday", "Wednesday", "Thursday", "Friday",
                        "Saturday", "Sunday"});
    auto* startEdit = new QTimeEdit(QTime(8, 0));
    startEdit->setDisplayFormat("HH:mm");
    auto* endEdit = new QTimeEdit(QTime(10, 0));
    endEdit->setDisplayFormat("HH:mm");
    auto* capacitySpin = new QSpinBox;
    capacitySpin->setRange(1, 500);
    capacitySpin->setValue(30);

    auto* addButton = new QPushButton("Add course");
    auto* saveButton = new QPushButton("Save changes");
    auto* deleteButton = new QPushButton("Delete course");
    auto* newButton = new QPushButton("New / clear form");

    auto* hint = new QLabel(
        "Select a course to edit it. A course ID can't be changed - "
        "delete the course and add it again instead.");
    hint->setWordWrap(true);
    hint->setStyleSheet("color: #666;");

    auto* status = new QLabel;
    status->setWordWrap(true);

    auto* form = new QFormLayout;
    form->addRow("Course ID:", idEdit);
    form->addRow("Name:", nameEdit);
    form->addRow("Instructor:", instructorEdit);
    form->addRow("Credits:", creditsSpin);
    form->addRow("Day:", dayCombo);
    form->addRow("Start time:", startEdit);
    form->addRow("End time:", endEdit);
    form->addRow("Capacity (seats):", capacitySpin);

    auto* box = new QGroupBox("Course details");
    auto* boxLayout = new QVBoxLayout(box);
    boxLayout->addLayout(form);
    boxLayout->addWidget(addButton);
    boxLayout->addWidget(saveButton);
    boxLayout->addWidget(deleteButton);
    boxLayout->addWidget(newButton);
    boxLayout->addWidget(hint);

    auto* rightColumn = new QVBoxLayout;
    rightColumn->addWidget(box);
    rightColumn->addStretch();

    auto* columns = new QHBoxLayout;
    columns->addWidget(table, 1);
    columns->addLayout(rightColumn);

    auto* root = new QVBoxLayout(panel);
    root->addLayout(columns);
    root->addWidget(status);

    // --- Helpers ---------------------------------------------------------------

    auto showStatus = [status](const QString& text, bool good) {
        status->setStyleSheet(good ? "color: #2e7d32;" : "color: #c62828;");
        status->setText(text);
    };

    auto selectedRow = [table]() -> int {
        const auto rows = table->selectionModel()->selectedRows();
        return rows.isEmpty() ? -1 : rows.first().row();
    };

    // With a row selected you can save or delete it; with none you can add.
    auto updateControls = [=]() {
        const bool hasSelection = selectedRow() >= 0;
        idEdit->setReadOnly(hasSelection);
        addButton->setEnabled(!hasSelection);
        saveButton->setEnabled(hasSelection);
        deleteButton->setEnabled(hasSelection);
    };

    auto clearForm = [=]() {
        idEdit->clear();
        nameEdit->clear();
        instructorEdit->clear();
        creditsSpin->setValue(3);
        dayCombo->setCurrentIndex(0);
        startEdit->setTime(QTime(8, 0));
        endEdit->setTime(QTime(10, 0));
        capacitySpin->setValue(30);
    };

    auto fillForm = [=](const Db::Course& c) {
        idEdit->setText(QString::fromStdString(c.id));
        nameEdit->setText(QString::fromStdString(c.name));
        instructorEdit->setText(QString::fromStdString(c.instructor));
        creditsSpin->setValue(c.credits);
        const int dayIndex = dayCombo->findText(QString::fromStdString(c.day));
        if (dayIndex >= 0) dayCombo->setCurrentIndex(dayIndex);
        startEdit->setTime(QTime::fromString(QString::fromStdString(c.startTime), "HH:mm"));
        endEdit->setTime(QTime::fromString(QString::fromStdString(c.endTime), "HH:mm"));
        capacitySpin->setValue(c.capacity);
    };

    auto readForm = [=]() {
        Db::Course c;
        c.id = idEdit->text().trimmed().toStdString();
        c.name = nameEdit->text().trimmed().toStdString();
        c.instructor = instructorEdit->text().trimmed().toStdString();
        c.credits = creditsSpin->value();
        c.day = dayCombo->currentText().toStdString();
        c.startTime = startEdit->time().toString("HH:mm").toStdString();
        c.endTime = endEdit->time().toString("HH:mm").toStdString();
        c.capacity = capacitySpin->value();
        return c;
    };

    // Reloads the table from the database and optionally re-selects a course.
    auto reload = [=](const QString& selectId = QString()) {
        const std::vector<Db::Course> courses = Db::listCourses(db);
        table->clearSelection();
        table->setRowCount(static_cast<int>(courses.size()));

        int row = 0;
        int selectRow = -1;
        for (const Db::Course& c : courses) {
            table->setItem(row, 0, new QTableWidgetItem(QString::fromStdString(c.id)));
            table->setItem(row, 1, new QTableWidgetItem(QString::fromStdString(c.name)));
            table->setItem(row, 2, new QTableWidgetItem(QString::fromStdString(c.instructor)));
            table->setItem(row, 3, new QTableWidgetItem(QString::number(c.credits)));
            table->setItem(row, 4, new QTableWidgetItem(QString::fromStdString(c.day)));
            table->setItem(row, 5, new QTableWidgetItem(
                QString("%1-%2").arg(QString::fromStdString(c.startTime),
                                     QString::fromStdString(c.endTime))));
            table->setItem(row, 6, new QTableWidgetItem(
                QString("%1/%2").arg(c.enrolled).arg(c.capacity)));
            if (QString::fromStdString(c.id) == selectId) selectRow = row;
            ++row;
        }
        if (selectRow >= 0) table->selectRow(selectRow);
        updateControls();
    };

    // Checks the form before it is sent to the database.
    auto formProblem = [=](const Db::Course& c) -> QString {
        if (c.id.empty() || c.name.empty()) return "Course ID and name are required.";
        if (c.endTime <= c.startTime) return "End time must be after the start time.";
        return QString();
    };

    // --- Actions ---------------------------------------------------------------

    // Picking a row copies that course into the form.
    QObject::connect(table, &QTableWidget::itemSelectionChanged, panel, [=]() {
        const int row = selectedRow();
        if (row >= 0 && table->item(row, 0)) {
            Db::Course c;
            if (Db::getCourse(db, table->item(row, 0)->text().toStdString(), c)) {
                fillForm(c);
            }
        }
        updateControls();
    });

    QObject::connect(newButton, &QPushButton::clicked, panel, [=]() {
        table->clearSelection();
        clearForm();
        updateControls();
        idEdit->setFocus();
    });

    QObject::connect(addButton, &QPushButton::clicked, panel, [=]() {
        const Db::Course c = readForm();
        const QString problem = formProblem(c);
        if (!problem.isEmpty()) {
            showStatus(problem, false);
            return;
        }

        std::string err;
        const QString id = QString::fromStdString(c.id);
        switch (Db::addCourse(db, c, err)) {
        case Db::Result::Ok:
            showStatus(QString("Course '%1' added.").arg(id), true);
            reload(id);
            break;
        case Db::Result::Duplicate:
            showStatus(QString("A course with ID '%1' already exists.").arg(id), false);
            break;
        case Db::Result::NotFound:
        case Db::Result::Error:
            showStatus(QString("Database error: %1").arg(QString::fromStdString(err)), false);
            break;
        }
    });

    QObject::connect(saveButton, &QPushButton::clicked, panel, [=]() {
        const Db::Course c = readForm();
        if (c.id.empty()) return;
        const QString problem = formProblem(c);
        if (!problem.isEmpty()) {
            showStatus(problem, false);
            return;
        }

        std::string err;
        const QString id = QString::fromStdString(c.id);
        switch (Db::updateCourse(db, c, err)) {
        case Db::Result::Ok:
            showStatus(QString("Course '%1' updated.").arg(id), true);
            reload(id);
            break;
        case Db::Result::NotFound:
            showStatus(QString("Course '%1' no longer exists.").arg(id), false);
            clearForm();
            reload();
            break;
        case Db::Result::Duplicate:
        case Db::Result::Error:
            // updateCourse words its own message (e.g. capacity too low).
            showStatus(err.empty() ? QString("Database error.")
                                   : QString::fromStdString(err), false);
            break;
        }
    });

    QObject::connect(deleteButton, &QPushButton::clicked, panel, [=]() {
        const QString id = idEdit->text().trimmed();
        if (id.isEmpty() || selectedRow() < 0) return;

        const auto answer = QMessageBox::question(
            panel, "Delete Course",
            QString("Delete course '%1'? It will also be removed from every "
                    "student's schedule. This cannot be undone.").arg(id),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (answer != QMessageBox::Yes) return;

        std::string err;
        switch (Db::deleteCourse(db, id.toStdString(), err)) {
        case Db::Result::Ok:
            showStatus(QString("Course '%1' deleted.").arg(id), true);
            clearForm();
            reload();
            break;
        case Db::Result::NotFound:
            showStatus(QString("Course '%1' no longer exists.").arg(id), false);
            clearForm();
            reload();
            break;
        case Db::Result::Duplicate:
        case Db::Result::Error:
            showStatus(QString("Database error: %1").arg(QString::fromStdString(err)), false);
            break;
        }
    });

    reload();
    return panel;
}

// --- Tab 3: modify a student's schedule ---------------------------------------

static QWidget* createScheduleEditorPanel(sqlite3* db) {
    auto* panel = new RefreshOnShow;

    auto* studentCombo = new QComboBox;
    auto* scheduleList = new QListWidget;
    auto* removeButton = new QPushButton("Remove selected course");
    auto* courseCombo = new QComboBox;
    auto* addButton = new QPushButton("Add to schedule");

    auto* status = new QLabel;
    status->setWordWrap(true);

    auto* studentRow = new QFormLayout;
    studentRow->addRow("Student:", studentCombo);

    auto* scheduleBox = new QGroupBox("Current schedule");
    auto* scheduleLayout = new QVBoxLayout(scheduleBox);
    scheduleLayout->addWidget(scheduleList);
    scheduleLayout->addWidget(removeButton);

    auto* addBox = new QGroupBox("Add a course");
    auto* addLayout = new QVBoxLayout(addBox);
    addLayout->addWidget(courseCombo);
    addLayout->addWidget(addButton);

    auto* root = new QVBoxLayout(panel);
    root->addLayout(studentRow);
    root->addWidget(scheduleBox, 1);
    root->addWidget(addBox);
    root->addWidget(status);

    // --- Helpers ---------------------------------------------------------------

    auto showStatus = [status](const QString& text, bool good) {
        status->setStyleSheet(good ? "color: #2e7d32;" : "color: #c62828;");
        status->setText(text);
    };

    auto updateButtons = [=]() {
        removeButton->setEnabled(scheduleList->currentItem() != nullptr);
        addButton->setEnabled(studentCombo->count() > 0 && courseCombo->count() > 0);
    };

    // Shows the schedule of whichever student is picked.
    auto loadSchedule = [=]() {
        scheduleList->clear();
        const QString student = studentCombo->currentText();
        if (!student.isEmpty()) {
            for (const Db::Course& c : Db::listRegistrations(db, student.toStdString())) {
                auto* item = new QListWidgetItem(courseLine(c));
                item->setData(Qt::UserRole, QString::fromStdString(c.id));
                scheduleList->addItem(item);
            }
        }
        updateButtons();
    };

    // Reloads both drop-downs (students and courses can change in the other
    // tabs, and seat counts change when a course is added or removed here),
    // keeping the current student and course picked if they still exist.
    auto reloadAll = [=]() {
        {
            const QSignalBlocker blocker(studentCombo);
            const QString previous = studentCombo->currentText();
            studentCombo->clear();
            for (const std::string& id : Db::listStudents(db)) {
                studentCombo->addItem(QString::fromStdString(id));
            }
            const int index = studentCombo->findText(previous);
            if (index >= 0) studentCombo->setCurrentIndex(index);
        }
        {
            const QSignalBlocker blocker(courseCombo);
            const QVariant previous = courseCombo->currentData();
            courseCombo->clear();
            for (const Db::Course& c : Db::listCourses(db, "", Db::Order::ByTime)) {
                courseCombo->addItem(courseSummary(c), QString::fromStdString(c.id));
            }
            const int index = courseCombo->findData(previous);
            if (index >= 0) courseCombo->setCurrentIndex(index);
        }
        loadSchedule();
    };

    // --- Actions ---------------------------------------------------------------

    QObject::connect(studentCombo, &QComboBox::currentIndexChanged, panel,
                     [=]() { loadSchedule(); });
    QObject::connect(scheduleList, &QListWidget::currentItemChanged, panel,
                     [=]() { updateButtons(); });

    // Same rules as the student's own Schedule Builder: free seat, no
    // duplicate, no time clash. Db::registerStudent words the message.
    QObject::connect(addButton, &QPushButton::clicked, panel, [=]() {
        const QString student = studentCombo->currentText();
        const QString course = courseCombo->currentData().toString();
        if (student.isEmpty() || course.isEmpty()) return;

        std::string err;
        if (Db::registerStudent(db, student.toStdString(), course.toStdString(), err) ==
            Db::Result::Ok) {
            showStatus(QString("Added %1 to %2's schedule.").arg(course, student), true);
        } else {
            showStatus(QString::fromStdString(err), false);
        }
        reloadAll();
    });

    QObject::connect(removeButton, &QPushButton::clicked, panel, [=]() {
        const QString student = studentCombo->currentText();
        auto* item = scheduleList->currentItem();
        if (student.isEmpty() || !item) return;
        const QString course = item->data(Qt::UserRole).toString();

        std::string err;
        switch (Db::unregisterStudent(db, student.toStdString(), course.toStdString(), err)) {
        case Db::Result::Ok:
            showStatus(QString("Removed %1 from %2's schedule.").arg(course, student), true);
            break;
        case Db::Result::NotFound:
            showStatus(QString("%1 was not on %2's schedule.").arg(course, student), false);
            break;
        case Db::Result::Duplicate:
        case Db::Result::Error:
            showStatus(QString("Database error: %1").arg(QString::fromStdString(err)), false);
            break;
        }
        reloadAll();
    });

    panel->onShow = reloadAll;
    reloadAll();
    return panel;
}

// --- Main admin window: one tab per job ---------------------------------------

static QWidget* createAdminWindow(sqlite3* db) {
    auto* window = new QWidget;
    window->setAttribute(Qt::WA_DeleteOnClose);
    window->setWindowTitle("Admin");

    auto* tabs = new QTabWidget;
    tabs->addTab(createManagerWindow(db), "Student logins");
    tabs->addTab(createCourseManagerPanel(db), "Courses");
    tabs->addTab(createScheduleEditorPanel(db), "Student schedules");

    auto* layout = new QVBoxLayout(window);
    layout->addWidget(tabs);

    window->resize(860, 520);
    return window;
}

// --- Login window ---------------------------------------------------------------

static QWidget* createLoginWindow(sqlite3* db) {
    auto* window = new QWidget;
    window->setAttribute(Qt::WA_DeleteOnClose);
    window->setWindowTitle("Admin Login");

    auto* userEdit = new QLineEdit; // Creating a new input field
    userEdit->setPlaceholderText("Username");
    auto* passwordEdit = new QLineEdit;
    passwordEdit->setEchoMode(QLineEdit::Password);
    passwordEdit->setPlaceholderText("Password");
    auto* loginButton = new QPushButton("Log In");
    auto* status = new QLabel;
    status->setWordWrap(true);
    status->setStyleSheet("color: #c62828;");

    auto* form = new QFormLayout;
    form->addRow("Username:", userEdit);
    form->addRow("Password:", passwordEdit);

    auto* layout = new QVBoxLayout(window);
    layout->addLayout(form);
    layout->addWidget(loginButton);
    layout->addWidget(status);

    QObject::connect(loginButton, &QPushButton::clicked, window, [=]() {
        const std::string user = userEdit->text().trimmed().toStdString();
        const std::string password = passwordEdit->text().toStdString();

        if (Db::verifyAdmin(db, user, password)) {
            QWidget* admin = createAdminWindow(db);
            admin->show();
            window->close();
        } else {
            status->setText("Invalid username or password.");
            passwordEdit->clear();
            passwordEdit->setFocus();
        }
    });

    // Enter in the username box jumps to password; Enter in password logs in.
    QObject::connect(userEdit, &QLineEdit::returnPressed, window,
                     [passwordEdit]() { passwordEdit->setFocus(); });
    QObject::connect(passwordEdit, &QLineEdit::returnPressed, loginButton,
                     &QPushButton::click);

    window->setMinimumWidth(320);
    return window;
}

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);

    std::string dbError;
    sqlite3* db = Db::open(dbError);
    if (!db) {
        QMessageBox::critical(nullptr, "Database error",
                              QString::fromStdString(dbError));
        return 1;
    }

    QWidget* login = createLoginWindow(db);
    login->show();

    int rc = app.exec();
    sqlite3_close(db);
    return rc;
}