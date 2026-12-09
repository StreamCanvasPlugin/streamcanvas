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
#include <QList>
#include <QPushButton>
#include <QScrollArea>
#include <QString>
#include <QTimer>

#include <functional>
#include <nlohmann/json.hpp>
#include <set>
#include <string>

class ScriptDataSource;

// Non-modal form for the properties a Lua script declares in `_properties`.
// It stores the source id, not a pointer, and looks the source up in the pool
// on every use. Edits are sent to the source 250 ms after the last change, and
// also when the dialog is hidden or a script button is pressed.
class ScriptPropertiesDialog : public QDialog {
    Q_OBJECT
public:
    ScriptPropertiesDialog(const QString& sourceId, QWidget* parent);

    // Rebuilds the form from the source's current declarations and values.
    // Edits that were not sent yet are dropped. Call after a source reload.
    void rebuild();
    // Sends pending edits to the source now.
    void apply();

signals:
    // The values on the source changed; the host saves the config.
    void valuesChanged();

protected:
    void hideEvent(QHideEvent* event) override;

private:
    // Reads one field. Returns false when the field holds an invalid value;
    // the last valid value is then kept.
    struct Field {
        std::string name;
        std::function<bool(nlohmann::json&)> read;
    };

    ScriptDataSource* source() const;
    void build(const nlohmann::json& values);
    void queueApply(const std::string& name);
    void restoreDefaults();

    QString m_sourceId;
    QScrollArea* m_scroll{nullptr};
    QPushButton* m_restoreBtn{nullptr};
    QTimer m_applyTimer;
    QTimer m_retryTimer;
    int m_retries{0};
    QList<Field> m_fields;
    // Names of the fields changed since the last apply(). Only these are saved,
    // so an untouched property keeps following the script's default.
    std::set<std::string> m_edited;
};
