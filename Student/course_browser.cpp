#include "course_browser.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

#include "course_table.h"
#include "courses.h"

QWidget* createCourseBrowser(sqlite3* db,
                             std::function<void(const QString&)> onCourseActivated) {
    auto* root = new QWidget;

    auto* searchEdit = new QLineEdit;
    searchEdit->setPlaceholderText("Search by course ID or name");
    searchEdit->setClearButtonEnabled(true);
    auto* refreshButton = new QPushButton("Refresh");
    auto* table = makeCourseTable();
    auto* summary = new QLabel;

    auto* searchRow = new QHBoxLayout;
    searchRow->addWidget(searchEdit, 1);
    searchRow->addWidget(refreshButton);

    auto* layout = new QVBoxLayout(root);
    layout->addLayout(searchRow);
    layout->addWidget(table, 1);
    layout->addWidget(summary);

    // Reloads from the database so seat counts stay current (an admin or
    // another student may have changed them since the window opened).
    auto reload = [=]() {
        const std::string query = searchEdit->text().trimmed().toStdString();
        const auto rows = Courses::list(db, query);
        fillCourseTable(table, rows);

        if (rows.empty()) {
            summary->setText(query.empty() ? "No courses have been added yet."
                                           : "No courses match your search.");
        } else {
            summary->setText(QString("%1 course(s)").arg(static_cast<int>(rows.size())));
        }
    };

    QObject::connect(searchEdit, &QLineEdit::textChanged, root, [=]() { reload(); });
    QObject::connect(refreshButton, &QPushButton::clicked, root, [=]() { reload(); });

    if (onCourseActivated) {
        QObject::connect(table, &QTableWidget::cellDoubleClicked, root,
                         [=](int row, int) {
                             onCourseActivated(table->item(row, 0)->text());
                         });
    }

    reload();
    return root;
}
