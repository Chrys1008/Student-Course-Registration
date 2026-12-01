#pragma once

// Shared Qt table for showing courses (used by Admin and Student apps).

#include <QAbstractItemView>
#include <QHeaderView>
#include <QString>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <vector>

#include "courses.h"

inline QTableWidget* makeCourseTable() {
    auto* table = new QTableWidget(0, 6);
    table->setHorizontalHeaderLabels(
        {"Course ID", "Name", "Instructor", "Day", "Time", "Seats"});
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->verticalHeader()->setVisible(false);
    table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    table->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    table->horizontalHeader()->setSectionResizeMode(4, QHeaderView::ResizeToContents);
    table->horizontalHeader()->setSectionResizeMode(5, QHeaderView::ResizeToContents);
    return table;
}

// Column 0 holds the course ID; read it back with table->item(row, 0)->text().
inline void fillCourseTable(QTableWidget* table,
                            const std::vector<Courses::Course>& rows) {
    table->setRowCount(0);  // also clears the selection
    table->setRowCount(static_cast<int>(rows.size()));
    for (int r = 0; r < static_cast<int>(rows.size()); ++r) {
        const Courses::Course& c = rows[r];
        const QString time = QString::fromStdString(c.start + "-" + c.end);
        const QString seats = QString("%1/%2").arg(c.enrolled).arg(c.capacity);
        const QString cells[6] = {
            QString::fromStdString(c.id),         QString::fromStdString(c.name),
            QString::fromStdString(c.instructor), QString::fromStdString(c.day),
            time,                                 seats};
        for (int col = 0; col < 6; ++col) {
            table->setItem(r, col, new QTableWidgetItem(cells[col]));
        }
    }
}

// Course ID of the selected row, or an empty string.
inline QString selectedCourseId(QTableWidget* table) {
    const auto rows = table->selectionModel()->selectedRows();
    if (rows.isEmpty()) return QString();
    return table->item(rows.first().row(), 0)->text();
}
