#include <QApplication>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>
#include <QWidget>

#include "db.h"

// --- Course list & search ----------------------------------------------------
// Shows every course; typing in the box narrows the list to course IDs that
// contain the text (case-insensitive). Read-only: registering for a course is
// a separate feature that can sit next to this panel.

static QWidget* createCourseBrowser(sqlite3* db) {
    auto* panel = new QWidget;

    auto* searchEdit = new QLineEdit;
    searchEdit->setPlaceholderText("Search by course ID (e.g. CS101)");
    searchEdit->setClearButtonEnabled(true);
    auto* refreshButton = new QPushButton("Refresh");

    auto* table = new QTableWidget(0, 5);
    table->setHorizontalHeaderLabels(
        {"Course ID", "Title", "Instructor", "Credits", "Meeting time"});
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->verticalHeader()->setVisible(false);
    table->horizontalHeader()->setStretchLastSection(true);

    auto* summary = new QLabel;

    auto* searchRow = new QHBoxLayout;
    searchRow->addWidget(searchEdit, 1);
    searchRow->addWidget(refreshButton);

    auto* layout = new QVBoxLayout(panel);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addLayout(searchRow);
    layout->addWidget(table, 1);
    layout->addWidget(summary);

    // Reloads the table using whatever is in the search box.
    auto reload = [=]() {
        const QString query = searchEdit->text().trimmed();
        const std::vector<Db::Course> courses = Db::listCourses(db, query.toStdString());

        table->setRowCount(static_cast<int>(courses.size()));
        int row = 0;
        for (const Db::Course& c : courses) {
            table->setItem(row, 0, new QTableWidgetItem(QString::fromStdString(c.id)));
            table->setItem(row, 1, new QTableWidgetItem(QString::fromStdString(c.title)));
            table->setItem(row, 2, new QTableWidgetItem(QString::fromStdString(c.instructor)));
            table->setItem(row, 3, new QTableWidgetItem(QString::number(c.credits)));
            table->setItem(row, 4, new QTableWidgetItem(QString::fromStdString(c.meetingTime)));
            ++row;
        }

        if (!courses.empty()) {
            summary->setText(QString("%1 course(s) shown.").arg(static_cast<int>(courses.size())));
        } else if (query.isEmpty()) {
            summary->setText("No courses have been added yet.");
        } else {
            summary->setText(QString("No course ID matches '%1'.").arg(query));
        }
    };

    QObject::connect(searchEdit, &QLineEdit::textChanged, panel, [=]() { reload(); });
    QObject::connect(refreshButton, &QPushButton::clicked, panel, [=]() { reload(); });

    reload();
    return panel;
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

    QWidget window;
    window.setWindowTitle("Student Login");

    auto* idEdit = new QLineEdit;
    idEdit->setPlaceholderText("Student ID");
    auto* passwordEdit = new QLineEdit;
    passwordEdit->setEchoMode(QLineEdit::Password);
    passwordEdit->setPlaceholderText("Password");
    auto* loginButton = new QPushButton("Log In");
    auto* status = new QLabel;
    status->setWordWrap(true);
    status->setStyleSheet("color: #c62828;");

    auto* form = new QFormLayout;
    form->addRow("Student ID:", idEdit);
    form->addRow("Password:", passwordEdit);

    auto* layout = new QVBoxLayout(&window);
    layout->addLayout(form);
    layout->addWidget(loginButton);
    layout->addWidget(status);

    int attempts = 0;
    const int maxAttempts = 3;

    QObject::connect(loginButton, &QPushButton::clicked, [=, &attempts, &window]() {
        const QString id = idEdit->text().trimmed();
        const QString password = passwordEdit->text();

        if (Db::verifyStudent(db, id.toStdString(), password.toStdString())) {
            // Placeholder home screen: course list, registration, cancel
            // and schedule views will live here.
            // cancel and schedule views can be added alongside them.
            auto* home = new QWidget;
            home->setAttribute(Qt::WA_DeleteOnClose);
            home->setWindowTitle("Course Registration");
            auto* homeLayout = new QVBoxLayout(home);
            homeLayout->addWidget(new QLabel(QString("Welcome, %1!").arg(id)));
            homeLayout->addWidget(createCourseBrowser(db), 1);
            home->resize(720, 460);
            home->show();
            window.close();
            return;
        }

        ++attempts;
        passwordEdit->clear();

        if (attempts >= maxAttempts) {
            status->setText("Too many failed attempts.");
            idEdit->setEnabled(false);
            passwordEdit->setEnabled(false);
            loginButton->setEnabled(false);
        } else {
            status->setText(QString("Invalid student ID or password. (%1/%2)")
                                .arg(attempts)
                                .arg(maxAttempts));
            passwordEdit->setFocus();
        }
    });

    // Enter in the ID box jumps to password; Enter in password logs in.
    QObject::connect(idEdit, &QLineEdit::returnPressed,
                     [passwordEdit]() { passwordEdit->setFocus(); });
    QObject::connect(passwordEdit, &QLineEdit::returnPressed,
                     loginButton, &QPushButton::click);

    window.setMinimumWidth(320);
    window.show();

    int rc = app.exec();
    sqlite3_close(db);
    return rc;
}