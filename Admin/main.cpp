#include <QApplication>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QTabWidget>
#include <QVBoxLayout>
#include <QWidget>

#include "course_admin.h"
#include "db.h"

// --- Main window: manage student credentials ---------------------------------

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

// --- Admin window: one tab per admin feature ---------------------------------------

static QWidget* createAdminWindow(sqlite3* db) {
    auto* window = new QWidget;
    window->setAttribute(Qt::WA_DeleteOnClose);
    window->setWindowTitle("Admin - Course Registration");

    const AdminPanel courses = createCourseManagerPanel(db);
    const AdminPanel schedules = createScheduleEditorPanel(db);

    auto* tabs = new QTabWidget;
    tabs->addTab(createManagerWindow(db), "Student Logins");
    tabs->addTab(courses.widget, "Courses");
    tabs->addTab(schedules.widget, "Student Schedules");

    // Tabs share data (students, courses, seat counts), so reload on switch.
    QObject::connect(tabs, &QTabWidget::currentChanged, window, [=](int index) {
        if (index == 1) courses.refresh();
        if (index == 2) schedules.refresh();
    });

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

    auto* userEdit = new QLineEdit;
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
            QWidget* adminWindow = createAdminWindow(db);
            adminWindow->show();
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