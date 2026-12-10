#pragma once

#include <functional>
#include <string>

#include <QColor>
#include <QList>
#include <QString>
#include <QUndoCommand>

#include <nlohmann/json.hpp>

#include "engine/element_text.h"
#include "engine/title.h"
#include "engine/visual_element.h"

#include "TitleDocument.h"

// ── SetTitleDimensionsCmd ─────────────────────────────────────────────────────

class SetTitleDimensionsCmd : public QUndoCommand {
public:
    SetTitleDimensionsCmd(TitleDocument* doc, int width, int height,
                          QUndoCommand* parent = nullptr);
    void undo() override;
    void redo() override;

private:
    TitleDocument* m_doc;
    int m_beforeW, m_beforeH;
    int m_afterW, m_afterH;
};

// ── SetTitleNameCmd ───────────────────────────────────────────────────────────

class SetTitleNameCmd : public QUndoCommand {
public:
    SetTitleNameCmd(TitleDocument* doc, const QString& after, QUndoCommand* parent = nullptr);
    void undo() override;
    void redo() override;

private:
    TitleDocument* m_doc;
    QString m_before;
    QString m_after;
};

// ── SetBrandColorsCmd ─────────────────────────────────────────────────────────

class SetBrandColorsCmd : public QUndoCommand {
public:
    SetBrandColorsCmd(TitleDocument* doc, QList<QColor> after, QUndoCommand* parent = nullptr);
    void undo() override;
    void redo() override;

private:
    TitleDocument* m_doc;
    QList<QColor> m_before;
    QList<QColor> m_after;
};

// ── ElemMergeTag — unique ids for collapsing rapid spinbox edits ──────────────

namespace ElemMergeTag {
enum : int {
    ZOrder   = 1000,
    X        = 1001,
    Y        = 1002,
    W        = 1003,
    H        = 1004,
    Rotation = 1005,
    Opacity  = 1006,
    StrokeW  = 1007,
    ShearX      = 1008,
    ShearY      = 1009,
    LineSpacing = 1010,
    CharSpacing = 1011,
    TextContent = 1012,
    FillPaint   = 1013,
    StrokePaint = 1014,
};
}

// ── SetElementFieldCmd ────────────────────────────────────────────────────────
// Generic command for a single scalar field on a VisualElement.
// Accessor returns a T& from the VisualElement (direct field or cast to subclass).
// T must be copyable.

template <typename T>
class SetElementFieldCmd : public QUndoCommand {
public:
    SetElementFieldCmd(TitleDocument* doc, std::string ei, T after,
                       std::function<T&(VisualElement&)> accessor, const QString& fieldName,
                       int mergeTag = -1, QUndoCommand* parent = nullptr)
        : QUndoCommand(parent), m_doc(doc), m_ei(std::move(ei)), m_after(std::move(after)),
          m_accessor(std::move(accessor)), m_mergeTag(mergeTag)
    {
        setText(QString("Set element %1").arg(fieldName));
        try {
            m_before = m_accessor(m_doc->getElement(m_ei));
        } catch (const std::runtime_error&) {}
    }

    void undo() override
    {
        m_doc->applyMutation([&](Title&) {
            try { m_accessor(m_doc->getElement(m_ei)) = m_before; }
            catch (const std::runtime_error&) {}
        });
    }

    void redo() override
    {
        m_doc->applyMutation([&](Title&) {
            try { m_accessor(m_doc->getElement(m_ei)) = m_after; }
            catch (const std::runtime_error&) {}
        });
    }

    int id() const override { return m_mergeTag; }

    bool mergeWith(const QUndoCommand* other) override
    {
        if (other->id() != id() || id() == -1) return false;
        const auto* o = static_cast<const SetElementFieldCmd<T>*>(other);
        if (o->m_ei != m_ei) return false;
        m_after = o->m_after;
        return true;
    }

private:
    TitleDocument* m_doc;
    std::string    m_ei;
    T              m_before;
    T              m_after;
    std::function<T&(VisualElement&)> m_accessor;
    int            m_mergeTag;
};

// ── SetElementBoundsCmd ───────────────────────────────────────────────────────
// Stores a full Rectangle; merges when the same element and same merge tag.

class SetElementBoundsCmd : public QUndoCommand {
public:
    SetElementBoundsCmd(TitleDocument* doc, std::string ei, Rectangle after,
                        int mergeTag = -1, QUndoCommand* parent = nullptr);
    void undo() override;
    void redo() override;
    int  id() const override;
    bool mergeWith(const QUndoCommand* other) override;

private:
    TitleDocument* m_doc;
    std::string    m_ei;
    Rectangle      m_before;
    Rectangle      m_after;
    int            m_mergeTag;
};

// ── SetElementRotationCmd ─────────────────────────────────────────────────────

class SetElementRotationCmd : public QUndoCommand {
public:
    SetElementRotationCmd(TitleDocument* doc, std::string ei, float after,
                          int mergeTag = ElemMergeTag::Rotation, QUndoCommand* parent = nullptr);
    void undo() override;
    void redo() override;
    int  id() const override;
    bool mergeWith(const QUndoCommand* other) override;

private:
    TitleDocument* m_doc;
    std::string    m_ei;
    float          m_before;
    float          m_after;
    int            m_mergeTag;
};

// ── SetElementShearCmd ────────────────────────────────────────────────────────
// Stores shearX and shearY together; separate merge tags for X vs Y.

class SetElementShearCmd : public QUndoCommand {
public:
    SetElementShearCmd(TitleDocument* doc, std::string ei,
                       float shearX, float shearY, int mergeTag,
                       QUndoCommand* parent = nullptr);
    void undo() override;
    void redo() override;
    int  id() const override;
    bool mergeWith(const QUndoCommand* other) override;

private:
    TitleDocument* m_doc;
    std::string    m_ei;
    float m_beforeX, m_beforeY;
    float m_afterX,  m_afterY;
    int   m_mergeTag;
};

// ── SetElementPaintCmd ────────────────────────────────────────────────────────

class SetElementPaintCmd : public QUndoCommand {
public:
    enum class Target { Fill, Stroke };

    SetElementPaintCmd(TitleDocument* doc, std::string ei, Target target,
                       const Paint& after, int mergeTag = -1, QUndoCommand* parent = nullptr);
    void undo() override;
    void redo() override;
    int  id() const override;
    bool mergeWith(const QUndoCommand* other) override;

private:
    TitleDocument* m_doc;
    std::string    m_ei;
    Target         m_target;
    Paint          m_before;
    Paint          m_after;
    int            m_mergeTag;

    Paint& paintRef(VisualElement& el) const;
};

// ── SetElementAnimCmd ─────────────────────────────────────────────────────────

class SetElementAnimCmd : public QUndoCommand {
public:
    enum class Target { AnimIn, AnimOut, DataAnimIn, DataAnimOut };

    SetElementAnimCmd(TitleDocument* doc, std::string ei, Target target,
                      const AnimationDef& after, QUndoCommand* parent = nullptr);
    void undo() override;
    void redo() override;

private:
    TitleDocument* m_doc;
    std::string    m_ei;
    Target         m_target;
    AnimationDef   m_before;
    AnimationDef   m_after;

    AnimationDef& animRef(VisualElement& el) const;
};

// ── SetChildrenPaddingCmd ─────────────────────────────────────────────────────

class SetChildrenPaddingCmd : public QUndoCommand {
public:
    SetChildrenPaddingCmd(TitleDocument* doc, std::string ei, float top,
                          float right, float bottom, float left, QUndoCommand* parent = nullptr);
    void undo() override;
    void redo() override;

private:
    TitleDocument* m_doc;
    std::string    m_ei;
    float m_before[4];
    float m_after[4];
};

// ── SetElementShadowCmd ───────────────────────────────────────────────────────

class SetElementShadowCmd : public QUndoCommand {
public:
    SetElementShadowCmd(TitleDocument* doc, std::string ei,
                        const VisualElement::DropShadow& after, QUndoCommand* parent = nullptr);
    void undo() override;
    void redo() override;

private:
    TitleDocument*          m_doc;
    std::string             m_ei;
    VisualElement::DropShadow m_before, m_after;
};

// ── SetCornerRadiusCmd ────────────────────────────────────────────────────────

class SetCornerRadiusCmd : public QUndoCommand {
public:
    SetCornerRadiusCmd(TitleDocument* doc, std::string ei, float tl, float tr,
                       float br, float bl, QUndoCommand* parent = nullptr);
    void undo() override;
    void redo() override;

private:
    TitleDocument* m_doc;
    std::string    m_ei;
    float m_before[4];
    float m_after[4];
};

// ── SetElementIdCmd — undoable element rename ─────────────────────────────────

class SetElementIdCmd : public QUndoCommand {
public:
    SetElementIdCmd(TitleDocument* doc, std::string oldId, std::string newId,
                    QUndoCommand* parent = nullptr);
    void undo() override;
    void redo() override;

private:
    TitleDocument* m_doc;
    std::string    m_oldId;
    std::string    m_newId;
};

// ── CopyElementStyleCmd ───────────────────────────────────────────────────────
// Copies fill/stroke/strokeWidth/cornerRadius/opacity/shadow from src onto dst as
// one undoable action. If both src and dst are TextElement, also copies font +
// textStyle. Type mismatches only touch the common VisualElement style fields.

class CopyElementStyleCmd : public QUndoCommand {
public:
    CopyElementStyleCmd(TitleDocument* doc, std::string srcEi, std::string dstEi,
                        QUndoCommand* parent = nullptr);
    void undo() override;
    void redo() override;

private:
    struct StyleSnapshot {
        Paint fill, stroke;
        float strokeWidth{0.0f};
        float cornerRadius[4]{0, 0, 0, 0};
        float opacity{1.0f};
        VisualElement::DropShadow shadow;
        bool hasTextStyle{false};
        TextElement::Font font;
        TextElement::TextStyle textStyle;
    };

    TitleDocument* m_doc;
    std::string    m_dstEi;
    StyleSnapshot  m_before, m_after;

    static StyleSnapshot capture(const VisualElement& src, bool wantTextStyle);
    void apply(const StyleSnapshot& s);
};

// ── Structural: Add / Remove Element ─────────────────────────────────────────

class AddElementCmd : public QUndoCommand {
public:
    AddElementCmd(TitleDocument* doc, nlohmann::json elementJson,
                  QUndoCommand* parent = nullptr);
    void undo() override;
    void redo() override;

private:
    TitleDocument* m_doc;
    nlohmann::json m_json;
    std::string    m_id;
};

// Removes an element together with all its descendants. The constructor
// snapshots the whole subtree, so construct it right before pushing it. An
// unknown id (for example a child already removed with its parent earlier in a
// macro) gives a command that does nothing.
class RemoveElementCmd : public QUndoCommand {
public:
    RemoveElementCmd(TitleDocument* doc, std::string ei, QUndoCommand* parent = nullptr);
    void undo() override;
    void redo() override;

private:
    struct Node {
        std::string    id;
        nlohmann::json snapshot;
        int            position;   // index in Title::elements when snapshotted
    };

    TitleDocument*    m_doc;
    std::vector<Node> m_nodes;     // parent before children (pre-order)
};

// ── Structural: Replace Element (whole-element edit) ─────────────────────────

// Swaps an element for one parsed from JSON, in the same vector slot, keeping
// its parent and children. The id, type and parent in the JSON are ignored.
// The constructor throws on an unknown id or invalid JSON, so construct it
// before pushing it on the undo stack.
class ReplaceElementCmd : public QUndoCommand {
public:
    ReplaceElementCmd(TitleDocument* doc, std::string id, nlohmann::json after,
                      QUndoCommand* parent = nullptr);
    void undo() override;
    void redo() override;

private:
    TitleDocument* m_doc;
    std::string    m_id;
    nlohmann::json m_before;
    nlohmann::json m_after;
    // Direct children's local bounds before the first redo, restored on undo.
    std::vector<std::pair<std::string, Rectangle>> m_childBounds;

    void apply(const nlohmann::json& j, bool restoreChildBounds);
};

// ── Structural: Set Element Parent ───────────────────────────────────────────

class SetElementParentCmd : public QUndoCommand {
public:
    SetElementParentCmd(TitleDocument* doc, std::string elementId,
                        std::string newParentId,   // empty string = root
                        QUndoCommand* parent = nullptr);
    void undo() override;
    void redo() override;

private:
    TitleDocument* m_doc;
    std::string    m_elementId;
    std::string    m_oldParentId;
    std::string    m_newParentId;

    void doReparent(const std::string& fromId, const std::string& toId);
};

// ── Structural: Move Element ──────────────────────────────────────────────────

class MoveElementCmd : public QUndoCommand {
public:
    MoveElementCmd(TitleDocument* doc, int fromIndex, int toIndex, QUndoCommand* parent = nullptr);
    void undo() override;
    void redo() override;

private:
    TitleDocument* m_doc;
    int m_from;
    int m_to;

    void doMove(int from, int to);
};
