#include <QApplication>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QVBoxLayout>
#include <QWidget>

#include "db.h"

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
    window.setWindowTitle("Admin - Add Student Login");

    auto* idEdit = new QLineEdit;
    idEdit->setPlaceholderText("Student ID");
    auto* passwordEdit = new QLineEdit;
    passwordEdit->setPlaceholderText("Password");
    auto* addButton = new QPushButton("Add Student");
    auto* status = new QLabel;
    status->setWordWrap(true);

    auto* form = new QFormLayout;
    form->addRow("Student ID:", idEdit);
    form->addRow("Password:", passwordEdit);

    auto* layout = new QVBoxLayout(&window);
    layout->addLayout(form);
    layout->addWidget(addButton);
    layout->addWidget(status);

    auto showStatus = [status](const QString& text, bool good) {
        status->setStyleSheet(good ? "color: #2e7d32;" : "color: #c62828;");
        status->setText(text);
    };

    QObject::connect(addButton, &QPushButton::clicked, [=]() {
        const QString id = idEdit->text().trimmed();
        const QString password = passwordEdit->text();

        if (id.isEmpty() || password.isEmpty()) {
            showStatus("Student ID and password are required.", false);
            return;
        }

        std::string err;
        switch (Db::addStudent(db, id.toStdString(), password.toStdString(), err)) {
        case Db::AddResult::Ok:
            showStatus(QString("Student '%1' added.").arg(id), true);
            idEdit->clear();
            passwordEdit->clear();
            idEdit->setFocus();
            break;
        case Db::AddResult::Duplicate:
            showStatus(QString("A student with ID '%1' already exists.").arg(id), false);
            break;
        case Db::AddResult::Error:
            showStatus(QString("Database error: %1").arg(QString::fromStdString(err)), false);
            break;
        }
    });

    // Enter in the ID box jumps to password; Enter in password submits.
    QObject::connect(idEdit, &QLineEdit::returnPressed,
                     [passwordEdit]() { passwordEdit->setFocus(); });
    QObject::connect(passwordEdit, &QLineEdit::returnPressed,
                     addButton, &QPushButton::click);

    window.setMinimumWidth(320);
    window.show();

    int rc = app.exec();
    sqlite3_close(db);
    return rc;
}