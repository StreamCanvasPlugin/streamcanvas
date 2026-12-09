/*
StreamCanvas — Animated broadcast graphics source for OBS Studio
Copyright (C) 2026 Diego Lopes <diego95lopes@gmail.com>

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License along
with this program; if not, see <https://www.gnu.org/licenses/>.
*/

#pragma once

#include <QDialog>
#include <QLabel>
#include <QLineEdit>
#include <QList>
#include <QMenu>
#include <QPair>
#include <QString>
#include <QStringList>
#include <QTableWidget>
#include <QToolButton>

// One column of a manual data source's table. `name` is the element id the
// title looks this column up by; `image` says whether its cells hold a
// filesystem path (shown as a thumbnail with browse/clear buttons) or text.
struct ManualColumnRow {
    QString name;
    bool image{false};
};

// Editor for a "manual input" data source: the operator types the records by
// hand instead of pointing at a CSV or script. Like SettingsDialog and
// TitleSettingsDialog, this dialog owns no pool/scene state and does no I/O
// beyond the QFileDialog used to pick an image path.
//
// The columns come from the title's elements, chosen in the "Elements" menu.
// The dialog keeps its own model (m_cols/m_rows) and renders the records table
// from it. An unchecked column stays in the model with `visible` false, so its
// name, type and cells are restored when it is checked again. columns() and
// rows() return the visible columns only.
class ManualSourceDialog : public QDialog {
    Q_OBJECT
public:
    explicit ManualSourceDialog(QWidget* parent = nullptr);

    // Ids of the title's text and image elements. Call before setTable().
    // A column whose name matches one of them takes that element's type.
    void setElements(const QStringList& textIds, const QStringList& imageIds);

    // Replaces the model and the table. All given columns start visible.
    void setTable(const QString& name, const QList<ManualColumnRow>& columns,
                  const QList<QStringList>& rows);

    QString tableName() const;
    QList<ManualColumnRow> columns() const;
    QList<QStringList> rows() const;

    void accept() override;

private:
    struct Column {
        QString name;
        bool image{false};
        bool visible{true};
    };

    void rebuildElementsMenu();
    void onElementToggled(const QString& name, bool on);
    bool isChecked(const QString& name) const;
    bool imageFor(const QString& name, bool fallback) const;

    // Rebuilds the records table from the model and selects `selectRow`
    // (-1 = none).
    void rebuildRecordsTable(int selectRow);
    void updateButtons();
    // Closes an open cell editor so its text reaches the model. Call before
    // any structural change.
    void commitEdits();
    void addRecord();
    void duplicateRecord();
    void removeRecord();
    void moveRecord(int delta);
    void onRecordCellChanged(int row, int col);

    QWidget* makeImageCell(const QString& path);
    void setImageCell(QWidget* container, const QString& path);
    void onImageAction(QWidget* container, bool clear);
    // Row and model column of the cell holding `w`. A cell's position changes
    // whenever the table is rebuilt, so handlers resolve it from the widget at
    // click time instead of capturing a row or column index.
    QPair<int, int> recordsPositionOf(QWidget* w) const;

    QLineEdit* m_nameEdit{nullptr};
    QToolButton* m_elementsBtn{nullptr};
    QMenu* m_elementsMenu{nullptr};
    QLabel* m_hint{nullptr};
    QTableWidget* m_recordsTable{nullptr};
    QToolButton* m_addBtn{nullptr};
    QToolButton* m_duplicateBtn{nullptr};
    QToolButton* m_removeBtn{nullptr};
    QToolButton* m_upBtn{nullptr};
    QToolButton* m_downBtn{nullptr};

    QStringList m_textIds;
    QStringList m_imageIds;

    // Every row has one cell per entry of m_cols, visible or not.
    QList<Column> m_cols;
    QList<QStringList> m_rows;
    // Table column -> index into m_cols, for the visible columns.
    QList<int> m_visible;
};
