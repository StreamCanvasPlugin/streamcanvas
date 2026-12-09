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

#include "manual-source-dialog.h"
#include "icons.h"
#include "ui-util.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QImageReader>
#include <QSignalBlocker>
#include <QSizePolicy>
#include <QVBoxLayout>
#include <QWidgetAction>

namespace {
constexpr int kThumbSize = 32;
}

ManualSourceDialog::ManualSourceDialog(QWidget* parent) : QDialog(parent)
{
    setWindowTitle("Custom Data Source");
    setMinimumSize(640, 480);
    setWindowFlags(windowFlags() | Qt::Window);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(8, 8, 8, 8);
    layout->setSpacing(6);

    // -- Name ---------------------------------------------------------------
    auto* form = new QFormLayout();
    m_nameEdit = new QLineEdit();
    form->addRow(new QLabel("Name:"), m_nameEdit);
    layout->addLayout(form);

    // -- Toolbar: Elements menu and record buttons ----------------------------
    auto* toolbar = new QHBoxLayout();
    toolbar->addWidget(new QLabel("Records"));
    toolbar->addStretch();

    m_elementsMenu = new QMenu(this);
    m_elementsBtn = new QToolButton();
    m_elementsBtn->setText("Elements");
    m_elementsBtn->setToolTip("Choose which elements have a column");
    m_elementsBtn->setPopupMode(QToolButton::InstantPopup);
    m_elementsBtn->setMenu(m_elementsMenu);
    toolbar->addWidget(m_elementsBtn);

    m_addBtn = makeIconButton(Icons16::Action_Plus, "Add record");
    m_duplicateBtn = makeIconButton(Icons16::Action_Duplicate, "Duplicate record");
    m_removeBtn = makeIconButton(Icons16::Action_Trash, "Delete record");
    m_upBtn = makeIconButton(Icons16::Navigation_ArrowUp, "Move record up");
    m_downBtn = makeIconButton(Icons16::Navigation_ArrowDown, "Move record down");
    for (QToolButton* b : {m_addBtn, m_duplicateBtn, m_removeBtn, m_upBtn, m_downBtn})
        toolbar->addWidget(b);
    layout->addLayout(toolbar);

    connect(m_addBtn, &QToolButton::clicked, this, &ManualSourceDialog::addRecord);
    connect(m_duplicateBtn, &QToolButton::clicked, this, &ManualSourceDialog::duplicateRecord);
    connect(m_removeBtn, &QToolButton::clicked, this, &ManualSourceDialog::removeRecord);
    connect(m_upBtn, &QToolButton::clicked, this, [this]() { moveRecord(-1); });
    connect(m_downBtn, &QToolButton::clicked, this, [this]() { moveRecord(1); });

    // -- Records ------------------------------------------------------------
    m_hint = new QLabel("Use the Elements menu to pick the columns of this table.");
    m_hint->setAlignment(Qt::AlignCenter);
    layout->addWidget(m_hint, 1);

    m_recordsTable = new QTableWidget(0, 0);
    m_recordsTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_recordsTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_recordsTable->verticalHeader()->setDefaultSectionSize(kThumbSize + 6);
    m_recordsTable->horizontalHeader()->setDefaultSectionSize(180);
    m_recordsTable->horizontalHeader()->setStretchLastSection(true);
    // Typing and F2 start an edit. A single click starts one through cellClicked.
    m_recordsTable->setEditTriggers(QAbstractItemView::AnyKeyPressed |
                                    QAbstractItemView::EditKeyPressed);
    connect(m_recordsTable, &QTableWidget::cellClicked, this, [this](int row, int col) {
        if (QTableWidgetItem* item = m_recordsTable->item(row, col))
            m_recordsTable->editItem(item);
    });
    connect(m_recordsTable, &QTableWidget::currentCellChanged, this, [this]() { updateButtons(); });
    // One connection for the whole table. The signal hands over the changed
    // item, so its position is read at fire time and cannot be stale.
    connect(m_recordsTable, &QTableWidget::itemChanged, this, [this](QTableWidgetItem* item) {
        if (item)
            onRecordCellChanged(item->row(), item->column());
    });
    layout->addWidget(m_recordsTable, 1);

    // -- Ok / Cancel --------------------------------------------------------
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    rebuildRecordsTable(-1);
}

void ManualSourceDialog::setElements(const QStringList& textIds, const QStringList& imageIds)
{
    m_textIds = textIds;
    m_imageIds = imageIds;
    rebuildElementsMenu();
}

void ManualSourceDialog::setTable(const QString& name, const QList<ManualColumnRow>& columns,
                                  const QList<QStringList>& rows)
{
    m_nameEdit->setText(name);
    m_cols.clear();
    for (const ManualColumnRow& c : columns)
        m_cols.push_back({c.name, imageFor(c.name, c.image), true});
    m_rows = rows;
    for (QStringList& r : m_rows)
        while (r.size() < m_cols.size())
            r.push_back(QString());

    rebuildElementsMenu();
    rebuildRecordsTable(-1);
}

QString ManualSourceDialog::tableName() const
{
    return m_nameEdit->text();
}

QList<ManualColumnRow> ManualSourceDialog::columns() const
{
    QList<ManualColumnRow> out;
    for (const Column& c : m_cols) {
        if (c.visible)
            out.push_back({c.name, c.image});
    }
    return out;
}

QList<QStringList> ManualSourceDialog::rows() const
{
    QList<QStringList> out;
    for (const QStringList& r : m_rows) {
        QStringList cells;
        for (int i = 0; i < m_cols.size(); ++i) {
            if (m_cols[i].visible)
                cells.push_back(r.value(i));
        }
        out.push_back(cells);
    }
    return out;
}

void ManualSourceDialog::accept()
{
    commitEdits();
    QDialog::accept();
}

// -- Elements menu -----------------------------------------------------------

bool ManualSourceDialog::imageFor(const QString& name, bool fallback) const
{
    if (m_imageIds.contains(name))
        return true;
    if (m_textIds.contains(name))
        return false;
    return fallback;
}

bool ManualSourceDialog::isChecked(const QString& name) const
{
    for (const Column& c : m_cols) {
        if (c.name == name && c.visible)
            return true;
    }
    return false;
}

void ManualSourceDialog::rebuildElementsMenu()
{
    m_elementsMenu->clear();

    // Entries are checkbox widgets so the menu stays open while several are toggled.
    auto addEntry = [this](const QString& name, bool image) {
        auto* box = new QCheckBox(name.isEmpty() ? QString("(unnamed)") : name);
        box->setIcon(themedIcon(image ? Icons16::File_Picture : Icons16::File_Font));
        box->setContentsMargins(8, 2, 8, 2);
        box->setChecked(isChecked(name));
        connect(box, &QCheckBox::toggled, this,
                [this, name](bool on) { onElementToggled(name, on); });
        auto* action = new QWidgetAction(m_elementsMenu);
        action->setDefaultWidget(box);
        m_elementsMenu->addAction(action);
    };

    // Headings are disabled entries: OBS themes draw addSection() without its text.
    if (!m_textIds.isEmpty()) {
        m_elementsMenu->addAction("Text")->setEnabled(false);
        for (const QString& id : m_textIds)
            addEntry(id, false);
    }
    if (!m_imageIds.isEmpty()) {
        m_elementsMenu->addAction("Images")->setEnabled(false);
        for (const QString& id : m_imageIds)
            addEntry(id, true);
    }

    // Saved columns that match no element of this title stay listed, so they
    // can be unchecked and checked again.
    QStringList seen;
    bool header = false;
    for (const Column& c : m_cols) {
        if (m_textIds.contains(c.name) || m_imageIds.contains(c.name) || seen.contains(c.name))
            continue;
        if (!header) {
            m_elementsMenu->addAction("Not in this title")->setEnabled(false);
            header = true;
        }
        seen << c.name;
        addEntry(c.name, c.image);
    }

    if (m_elementsMenu->isEmpty())
        m_elementsMenu->addAction("No text or image elements")->setEnabled(false);
}

void ManualSourceDialog::onElementToggled(const QString& name, bool on)
{
    commitEdits();
    int select = m_recordsTable->currentRow();

    bool found = false;
    for (Column& c : m_cols) {
        if (c.name == name) {
            c.visible = on;
            found = true;
        }
    }
    if (!found && on) {
        m_cols.push_back({name, imageFor(name, false), true});
        for (QStringList& r : m_rows)
            r.push_back(QString());
    }
    rebuildRecordsTable(select);
}

// -- Records table -----------------------------------------------------------

void ManualSourceDialog::rebuildRecordsTable(int selectRow)
{
    {
        QSignalBlocker blocker(m_recordsTable);
        m_recordsTable->clearContents();
        // Drop to zero rows first: removing rows is what deletes the old image
        // cell widgets.
        m_recordsTable->setRowCount(0);

        m_visible.clear();
        for (int i = 0; i < m_cols.size(); ++i) {
            if (m_cols[i].visible)
                m_visible.push_back(i);
        }
        m_recordsTable->setColumnCount(m_visible.size());
        for (int c = 0; c < m_visible.size(); ++c) {
            const Column& col = m_cols[m_visible[c]];
            m_recordsTable->setHorizontalHeaderItem(
                c, new QTableWidgetItem(
                       themedIcon(col.image ? Icons16::File_Picture : Icons16::File_Font),
                       col.name.isEmpty() ? QString("(unnamed)") : col.name));
        }

        m_recordsTable->setRowCount(m_rows.size());
        for (int row = 0; row < m_rows.size(); ++row) {
            for (int c = 0; c < m_visible.size(); ++c) {
                int mc = m_visible[c];
                QString value = m_rows[row].value(mc);
                if (m_cols[mc].image)
                    m_recordsTable->setCellWidget(row, c, makeImageCell(value));
                else
                    m_recordsTable->setItem(row, c, new QTableWidgetItem(value));
            }
        }
    }

    bool any = !m_visible.isEmpty();
    m_recordsTable->setVisible(any);
    m_hint->setVisible(!any);
    if (any && selectRow >= 0 && selectRow < m_rows.size()) {
        m_recordsTable->selectRow(selectRow);
        m_recordsTable->scrollTo(m_recordsTable->model()->index(selectRow, 0));
    }
    updateButtons();
}

void ManualSourceDialog::updateButtons()
{
    int row = m_recordsTable->currentRow();
    bool selected = row >= 0 && row < m_rows.size();
    m_addBtn->setEnabled(!m_visible.isEmpty());
    m_duplicateBtn->setEnabled(selected);
    m_removeBtn->setEnabled(selected);
    m_upBtn->setEnabled(selected && row > 0);
    m_downBtn->setEnabled(selected && row < m_rows.size() - 1);
}

void ManualSourceDialog::commitEdits()
{
    // Moving focus to the table makes an open cell editor commit. The toolbar
    // buttons do not take focus, so an editor would otherwise stay open.
    if (m_recordsTable->isAncestorOf(focusWidget()))
        m_recordsTable->setFocus();
}

void ManualSourceDialog::addRecord()
{
    if (m_visible.isEmpty())
        return;
    commitEdits();
    QStringList row;
    row.resize(m_cols.size());
    m_rows.push_back(row);
    rebuildRecordsTable(m_rows.size() - 1);
}

void ManualSourceDialog::duplicateRecord()
{
    commitEdits();
    int row = m_recordsTable->currentRow();
    if (row < 0 || row >= m_rows.size())
        return;
    m_rows.insert(row + 1, m_rows[row]);
    rebuildRecordsTable(row + 1);
}

void ManualSourceDialog::removeRecord()
{
    commitEdits();
    int row = m_recordsTable->currentRow();
    if (row < 0 || row >= m_rows.size())
        return;
    m_rows.removeAt(row);
    rebuildRecordsTable(qMin(row, int(m_rows.size()) - 1));
}

void ManualSourceDialog::moveRecord(int delta)
{
    commitEdits();
    int row = m_recordsTable->currentRow();
    int target = row + delta;
    if (row < 0 || target < 0 || target >= m_rows.size())
        return;
    m_rows.move(row, target);
    rebuildRecordsTable(target);
}

void ManualSourceDialog::onRecordCellChanged(int row, int col)
{
    if (row < 0 || row >= m_rows.size() || col < 0 || col >= m_visible.size())
        return;
    QTableWidgetItem* item = m_recordsTable->item(row, col);
    if (item)
        m_rows[row][m_visible[col]] = item->text();
}

// -- Image cells -------------------------------------------------------------

QWidget* ManualSourceDialog::makeImageCell(const QString& path)
{
    auto* container = new QWidget();
    auto* hbox = new QHBoxLayout(container);
    hbox->setContentsMargins(2, 2, 2, 2);
    hbox->setSpacing(4);

    auto* thumb = new QLabel();
    thumb->setObjectName("thumb");
    thumb->setFixedSize(kThumbSize, kThumbSize);
    thumb->setAlignment(Qt::AlignCenter);
    hbox->addWidget(thumb);

    auto* name = new QLabel();
    name->setObjectName("name");
    name->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    hbox->addWidget(name, 1);

    auto* browseBtn = makeIconButton(Icons16::File_FolderOpen, "Browse...");
    auto* clearBtn = makeIconButton(Icons16::Action_Clear, "Clear image");
    hbox->addWidget(browseBtn);
    hbox->addWidget(clearBtn);

    // The handlers capture the container and resolve the position at click time.
    connect(browseBtn, &QToolButton::clicked, this,
            [this, container]() { onImageAction(container, false); });
    connect(clearBtn, &QToolButton::clicked, this,
            [this, container]() { onImageAction(container, true); });

    setImageCell(container, path);
    return container;
}

void ManualSourceDialog::setImageCell(QWidget* container, const QString& path)
{
    auto* thumb = container->findChild<QLabel*>("thumb");
    auto* name = container->findChild<QLabel*>("name");
    name->setText(QFileInfo(path).fileName());
    name->setToolTip(path);

    // Decode at thumbnail size so a large image file stays cheap.
    QImage image;
    if (!path.isEmpty()) {
        QImageReader reader(path);
        reader.setAutoTransform(true);
        // Qt's scaled PNG decoding returns noise for 1-bit images.
        if (reader.size().isValid() && reader.imageFormat() != QImage::Format_Mono)
            reader.setScaledSize(reader.size().scaled(kThumbSize, kThumbSize, Qt::KeepAspectRatio));
        image = reader.read();
        if (!image.isNull())
            image = image.scaled(kThumbSize, kThumbSize, Qt::KeepAspectRatio);
    }
    if (image.isNull())
        thumb->clear();
    else
        thumb->setPixmap(QPixmap::fromImage(image));
}

void ManualSourceDialog::onImageAction(QWidget* container, bool clear)
{
    QPair<int, int> pos = recordsPositionOf(container);
    int row = pos.first, col = pos.second;
    if (row < 0 || col < 0)
        return;
    m_recordsTable->selectRow(row);

    QString path;
    if (!clear) {
        path = QFileDialog::getOpenFileName(
            this, "Select Image", m_rows[row][col],
            "Images (*.png *.jpg *.jpeg *.bmp *.gif *.webp);;All Files (*)");
        if (path.isEmpty())
            return;
    }
    m_rows[row][col] = path;
    setImageCell(container, path);
}

QPair<int, int> ManualSourceDialog::recordsPositionOf(QWidget* w) const
{
    for (int r = 0; r < m_recordsTable->rowCount(); ++r) {
        for (int c = 0; c < m_visible.size(); ++c) {
            if (m_recordsTable->cellWidget(r, c) == w)
                return {r, m_visible[c]};
        }
    }
    return {-1, -1};
}
