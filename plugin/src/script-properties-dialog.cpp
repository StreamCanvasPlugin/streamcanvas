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

#include "script-properties-dialog.h"
#include "icons.h"
#include "shared-title.h"
#include "ui-util.h"

#include "engine/script.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QRegularExpression>
#include <QSignalBlocker>
#include <QSlider>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <utility>

using json = nlohmann::json;

namespace {

constexpr int kApplyDelayMs = 250;
// A script loads on its own thread. Wait up to 20 * 250 ms for its declarations.
constexpr int kRetryDelayMs = 250;
constexpr int kMaxRetries = 20;

QString qs(const std::string& s)
{
    return QString::fromStdString(s);
}

// The saved value if it has the wanted kind, otherwise the declared default.
template <typename Pred>
json pick(const ScriptProperty& p, const json& values, Pred ok)
{
    auto it = values.find(p.name);
    if (it != values.end() && ok(*it))
        return *it;
    return p.defaultValue;
}

int decimalsOf(double step)
{
    int d = 0;
    double scaled = step;
    while (d < 6 && std::abs(scaled - std::round(scaled)) > 1e-9) {
        ++d;
        scaled *= 10;
    }
    return d;
}

QDoubleSpinBox* makeSpin(const ScriptProperty& p, int decimals)
{
    auto* spin = new QDoubleSpinBox();
    spin->setDecimals(decimals);
    spin->setRange(p.min, p.max);
    spin->setSingleStep(p.step);
    spin->setPrefix(qs(p.prefix));
    spin->setSuffix(qs(p.suffix));
    return spin;
}

} // namespace

ScriptPropertiesDialog::ScriptPropertiesDialog(const QString& sourceId, QWidget* parent)
    : QDialog(parent), m_sourceId(sourceId)
{
    setWindowTitle("Script Properties");
    setMinimumSize(380, 300);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(8, 8, 8, 8);

    m_scroll = new QScrollArea();
    m_scroll->setWidgetResizable(true);
    m_scroll->setFrameShape(QFrame::NoFrame);
    layout->addWidget(m_scroll, 1);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close);
    m_restoreBtn = buttons->addButton("Restore defaults", QDialogButtonBox::ResetRole);
    connect(m_restoreBtn, &QPushButton::clicked, this, &ScriptPropertiesDialog::restoreDefaults);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    m_applyTimer.setSingleShot(true);
    m_applyTimer.setInterval(kApplyDelayMs);
    connect(&m_applyTimer, &QTimer::timeout, this, &ScriptPropertiesDialog::apply);

    m_retryTimer.setSingleShot(true);
    m_retryTimer.setInterval(kRetryDelayMs);
    connect(&m_retryTimer, &QTimer::timeout, this, [this]() {
        ++m_retries;
        if (ScriptDataSource* src = source())
            build(src->PropertyValues());
    });

    rebuild();
}

ScriptDataSource* ScriptPropertiesDialog::source() const
{
    return dynamic_cast<ScriptDataSource*>(g_scene.Pool().Get(m_sourceId.toStdString()));
}

void ScriptPropertiesDialog::rebuild()
{
    m_retries = 0;
    if (ScriptDataSource* src = source())
        build(src->PropertyValues());
}

void ScriptPropertiesDialog::hideEvent(QHideEvent* event)
{
    apply();
    QDialog::hideEvent(event);
}

void ScriptPropertiesDialog::queueApply(const std::string& name)
{
    m_edited.insert(name);
    m_applyTimer.start();
}

void ScriptPropertiesDialog::apply()
{
    m_applyTimer.stop();
    const std::set<std::string> edited = std::exchange(m_edited, {});
    ScriptDataSource* src = source();
    if (!src || edited.empty())
        return;

    // Start from the saved values so values with no declaration are kept.
    const json saved = src->PropertyValues();
    json values = saved;
    for (const Field& f : m_fields) {
        json v;
        if (edited.count(f.name) && f.read(v))
            values[f.name] = v;
    }
    // An invalid or reverted edit must not trigger _on_properties_changed.
    if (values == saved)
        return;
    src->SetPropertyValues(values);
    emit valuesChanged();
}

void ScriptPropertiesDialog::restoreDefaults()
{
    ScriptDataSource* src = source();
    if (!src)
        return;

    json values = src->PropertyValues();
    for (const ScriptProperty& p : src->Properties())
        values.erase(p.name);
    src->SetPropertyValues(values);
    emit valuesChanged();
    build(values);
}

void ScriptPropertiesDialog::build(const json& values)
{
    ScriptDataSource* src = source();
    if (!src)
        return;

    // Pending edits belong to the old form.
    m_applyTimer.stop();
    m_retryTimer.stop();
    m_edited.clear();
    m_fields.clear();

    const std::vector<ScriptProperty> props = src->Properties();
    m_restoreBtn->setEnabled(std::any_of(props.begin(), props.end(), [](const ScriptProperty& p) {
        return p.type != ScriptProperty::Type::Button;
    }));

    auto* page = new QWidget();
    auto* form = new QFormLayout(page);

    if (props.empty()) {
        bool loading = !src->LoadFailed() && m_retries < kMaxRetries;
        form->addRow(new QLabel(loading ? "Loading..." : "This script has no properties."));
        if (loading)
            m_retryTimer.start();
    }

    for (const ScriptProperty& p : props) {
        const QString tip = qs(p.tooltip);
        const QString label = p.label.empty() ? qs(p.name) : qs(p.label);
        QWidget* field = nullptr;

        switch (p.type) {
        case ScriptProperty::Type::String: {
            auto* edit = new QLineEdit();
            if (!p.mask.empty())
                edit->setInputMask(qs(p.mask));
            edit->setPlaceholderText(qs(p.placeholder));
            // The default as the widget shows it; an input mask adds its separators.
            const std::string defaultValue = p.defaultValue.get<std::string>();
            edit->setText(qs(defaultValue));
            const QString defaultText = edit->text();
            json cur = pick(p, values, [](const json& v) { return v.is_string(); });
            edit->setText(qs(cur.get<std::string>()));

            // The whole string must match. An invalid regex is ignored. The
            // default is always accepted, so an optional field can stay empty.
            QRegularExpression re(QRegularExpression::anchoredPattern(qs(p.pattern)));
            const bool usePattern = !p.pattern.empty() && re.isValid();
            const bool useMask = !p.mask.empty();
            auto valid = [edit, re, usePattern, useMask, defaultText]() {
                return edit->text() == defaultText ||
                       ((!useMask || edit->hasAcceptableInput()) &&
                        (!usePattern || re.match(edit->text()).hasMatch()));
            };
            auto check = [edit, valid, tip]() {
                bool ok = valid();
                edit->setStyleSheet(ok ? QString() : "QLineEdit { border: 1px solid #d9534f; }");
                edit->setToolTip(ok ? tip
                                    : QString("The value does not match the required format."));
            };
            check();
            connect(edit, &QLineEdit::textChanged, this, [this, check, name = p.name]() {
                check();
                queueApply(name);
            });
            m_fields.push_back({p.name, [edit, valid, defaultText, defaultValue](json& out) {
                                    if (!valid())
                                        return false;
                                    out = edit->text() == defaultText ? defaultValue
                                                                      : edit->text().toStdString();
                                    return true;
                                }});
            field = edit;
            break;
        }
        case ScriptProperty::Type::Number: {
            auto* spin = makeSpin(p, p.decimals);
            json cur = pick(p, values, [](const json& v) { return v.is_number(); });
            spin->setValue(cur.is_number() ? cur.get<double>() : p.min);
            connect(spin, &QDoubleSpinBox::valueChanged, this,
                    [this, name = p.name]() { queueApply(name); });
            const bool integer = p.decimals == 0;
            m_fields.push_back({p.name, [spin, integer](json& out) {
                                    if (integer)
                                        out = static_cast<long long>(std::llround(spin->value()));
                                    else
                                        out = spin->value();
                                    return true;
                                }});
            field = spin;
            break;
        }
        case ScriptProperty::Type::Slider: {
            // Ticks map to min + tick * step. The last tick is clamped to max,
            // so the maximum is reachable when the range is not a multiple of step.
            const double lo = p.min, hi = p.max, step = p.step;
            const int ticks = std::max(1, static_cast<int>(std::ceil((hi - lo) / step - 1e-9)));
            auto toValue = [=](int t) { return std::min(lo + t * step, hi); };
            auto toTick = [=](double v) {
                return std::clamp(static_cast<int>(std::lround((v - lo) / step)), 0, ticks);
            };

            auto* slider = new QSlider(Qt::Horizontal);
            slider->setRange(0, ticks);
            auto* spin = makeSpin(p, std::max(p.decimals, decimalsOf(step)));
            json cur = pick(p, values, [](const json& v) { return v.is_number(); });
            spin->setValue(cur.is_number() ? cur.get<double>() : lo);
            slider->setValue(toTick(spin->value()));

            connect(slider, &QSlider::valueChanged, this, [=, this, name = p.name](int t) {
                QSignalBlocker blocker(spin);
                spin->setValue(toValue(t));
                queueApply(name);
            });
            connect(spin, &QDoubleSpinBox::valueChanged, this, [=, this, name = p.name](double v) {
                QSignalBlocker blocker(slider);
                slider->setValue(toTick(v));
                queueApply(name);
            });
            m_fields.push_back({p.name, [spin](json& out) {
                                    out = spin->value();
                                    return true;
                                }});

            field = new QWidget();
            auto* hbox = new QHBoxLayout(field);
            hbox->setContentsMargins(0, 0, 0, 0);
            hbox->addWidget(slider, 1);
            hbox->addWidget(spin);
            break;
        }
        case ScriptProperty::Type::Boolean: {
            auto* box = new QCheckBox();
            json cur = pick(p, values, [](const json& v) { return v.is_boolean(); });
            box->setChecked(cur.is_boolean() && cur.get<bool>());
            connect(box, &QCheckBox::toggled, this, [this, name = p.name]() { queueApply(name); });
            m_fields.push_back({p.name, [box](json& out) {
                                    out = box->isChecked();
                                    return true;
                                }});
            field = box;
            break;
        }
        case ScriptProperty::Type::File: {
            auto* edit = new QLineEdit();
            json cur = pick(p, values, [](const json& v) { return v.is_string(); });
            edit->setText(cur.is_string() ? qs(cur.get<std::string>()) : QString());
            connect(edit, &QLineEdit::textChanged, this,
                    [this, name = p.name]() { queueApply(name); });

            auto* browseBtn = makeIconButton(Icons16::File_FolderOpen, "Browse...");
            auto* clearBtn = makeIconButton(Icons16::Action_Clear, "Clear");
            const QString filter = p.filter.empty() ? QString("All Files (*)") : qs(p.filter);
            connect(browseBtn, &QToolButton::clicked, this, [this, edit, filter]() {
                QString path =
                    QFileDialog::getOpenFileName(this, "Select File", edit->text(), filter);
                if (!path.isEmpty())
                    edit->setText(path);
            });
            connect(clearBtn, &QToolButton::clicked, edit, &QLineEdit::clear);
            m_fields.push_back({p.name, [edit](json& out) {
                                    out = edit->text().toStdString();
                                    return true;
                                }});

            field = new QWidget();
            auto* hbox = new QHBoxLayout(field);
            hbox->setContentsMargins(0, 0, 0, 0);
            hbox->addWidget(edit, 1);
            hbox->addWidget(browseBtn);
            hbox->addWidget(clearBtn);
            break;
        }
        case ScriptProperty::Type::Choice: {
            auto* combo = new QComboBox();
            for (const std::string& o : p.options)
                combo->addItem(qs(o));
            json cur = pick(p, values, [](const json& v) { return v.is_string(); });
            int idx = cur.is_string() ? combo->findText(qs(cur.get<std::string>())) : -1;
            combo->setCurrentIndex(std::max(idx, 0));
            connect(combo, &QComboBox::currentIndexChanged, this,
                    [this, name = p.name]() { queueApply(name); });
            m_fields.push_back({p.name, [combo](json& out) {
                                    if (combo->currentIndex() < 0)
                                        return false;
                                    out = combo->currentText().toStdString();
                                    return true;
                                }});
            field = combo;
            break;
        }
        case ScriptProperty::Type::Button: {
            auto* button = new QPushButton(label);
            button->setToolTip(tip);
            // Send pending edits first so the script sees them. Both go through
            // the source's job queue in order.
            connect(button, &QPushButton::clicked, this, [this, name = p.name]() {
                apply();
                if (ScriptDataSource* s = source())
                    s->PressButton(name);
            });
            form->addRow(button);
            break;
        }
        }

        if (field) {
            form->addRow(label, field);
            if (QLabel* l = qobject_cast<QLabel*>(form->labelForField(field)))
                l->setToolTip(tip);
            // A string field sets its own tooltip, which also reports a bad value.
            if (p.type != ScriptProperty::Type::String)
                field->setToolTip(tip);
        }
    }

    QWidget* old = m_scroll->takeWidget();
    m_scroll->setWidget(page);
    if (old)
        old->deleteLater();
}
