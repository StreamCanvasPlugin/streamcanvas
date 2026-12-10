#pragma once

#include <functional>
#include <string>

#include <QColor>
#include <QList>
#include <QObject>
#include <QString>
#include <QUndoStack>
#include <nlohmann/json.hpp>

#include "engine/title.h"
#include "engine/visual_element.h"

class TitleDocument : public QObject {
    Q_OBJECT
public:
    explicit TitleDocument(QObject* parent = nullptr);

    // File operations
    bool load(const QString& path);
    bool save();
    bool saveAs(const QString& path);

    // Accessors
    Title& title() { return m_title; }
    const Title& title() const { return m_title; }
    VisualElement& getElement(const std::string& elementId);
    QString filePath() const { return m_filePath; }
    bool isModified() const { return m_modified; }
    QString lastError() const { return m_lastError; }
    // Schema-version compatibility diagnostic from the most recent load()
    // (severity None when the file loaded cleanly, or on failure).
    const Title::LoadDiagnostic& lastLoadDiagnostic() const { return m_lastLoadDiagnostic; }

    // Display name (maps to title.name for persistence)
    QString titleName() const;

    QUndoStack* undoStack() { return &m_undoStack; }

    // Reset to an empty title, clearing file path and undo stack
    // `name`, `width` and `height` replace the defaults when given (non-empty / positive).
    // None of this goes on the undo stack, and the result is not marked modified.
    void reset(const QString& name = {}, int width = 0, int height = 0);

    // All mutations go through here; fn may freely modify m_title
    void applyMutation(std::function<void(Title&)> fn);

    // While suppressed, applyMutation() skips applyFitToChildren(). Used by
    // interactive canvas drags so a fitToChildren parent's compensating
    // re-anchor doesn't run at drag frequency (which would make the dragged
    // child's captured local-space drag origin go stale every move event).
    // Flipping this back to false does NOT itself run the fit or emit
    // anything — it only takes effect on the next applyMutation() call.
    void setFitToChildrenSuppressed(bool suppressed);
    bool isFitToChildrenSuppressed() const { return m_fitSuppressed; }

    // Runs the fit pass once and notifies, without going through a mutation.
    // Needed after a batch of suppressed mutations (a group-move commit) that
    // must not have the fit interleaved between its individual steps.
    void applyFitToChildrenNow();

    // Expose title name mutation (used by SetTitleNameCmd)
    void setTitleName(const QString& name);

    // Brand colors — persisted in title.metadata["brand_colors"]
    QList<QColor> brandColors() const { return m_brandColors; }
    void setBrandColors(const QList<QColor>& colors);
    static QList<QColor> defaultBrandColors();

    // Per-element lock state — persisted in title.metadata["locked_ids"], but
    // intentionally NOT on the undo stack (locking/unlocking is not undoable).
    bool isElementLocked(const std::string& id) const;
    void setElementLocked(const std::string& id, bool locked);

    // Serialization of a single element to JSON (for clipboard/undo snapshots)
    static nlohmann::json elementToJson(const VisualElement& el);

    // Next free element id for `prefix`: prefix + (highest numeric suffix among
    // elements[1..] + 1). idPrefixForType maps an element type to its prefix.
    std::string nextElementId(const std::string& prefix) const;
    static std::string idPrefixForType(const std::string& type);

signals:
    void documentChanged();
    void filePathChanged(const QString& path);
    void modifiedChanged(bool modified);

private:
    Title m_title;
    QUndoStack m_undoStack;
    QString m_filePath;
    bool m_modified{false};
    QString m_lastError;
    Title::LoadDiagnostic m_lastLoadDiagnostic;
    QList<QColor> m_brandColors;
    bool m_fitSuppressed{false};

    void applyFitToChildren();
    void setModified(bool modified);
};
