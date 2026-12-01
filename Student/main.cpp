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
            auto* home = new QWidget;
            home->setAttribute(Qt::WA_DeleteOnClose);
            home->setWindowTitle("Course Registration");
            auto* homeLayout = new QVBoxLayout(home);
            homeLayout->addWidget(new QLabel(QString("Welcome, %1!").arg(id)));
            home->resize(480, 320);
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