#include "RichText.h"

#include "engine/element_text.h"

#include <QColor>
#include <QStringList>
#include <QTextBlock>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextFragment>
#include <pango/pango.h>

namespace RichText {

namespace {

QString spanAttributes(const QTextCharFormat& f)
{
    QStringList a;
    if (f.hasProperty(QTextFormat::FontWeight))
        a << QString("weight=\"%1\"").arg(qBound(100, int(f.fontWeight()), 1000));
    if (f.hasProperty(QTextFormat::FontItalic))
        a << QString("style=\"%1\"").arg(f.fontItalic() ? "italic" : "normal");
    // fontUnderline() reads TextUnderlineStyle, or the older FontUnderline property.
    if (f.hasProperty(QTextFormat::TextUnderlineStyle) || f.hasProperty(QTextFormat::FontUnderline))
        a << QString("underline=\"%1\"").arg(f.fontUnderline() ? "single" : "none");
    if (f.hasProperty(QTextFormat::FontStrikeOut))
        a << QString("strikethrough=\"%1\"").arg(f.fontStrikeOut() ? "true" : "false");
    if (f.hasProperty(QTextFormat::ForegroundBrush) && f.foreground().style() != Qt::NoBrush) {
        const QColor c = f.foreground().color();
        a << QString("foreground=\"%1\"").arg(c.name(QColor::HexRgb));
        if (c.alpha() < 255)
            a << QString("fgalpha=\"%1\"").arg(qMax(1, qRound(c.alphaF() * 65535.0)));
    }
    return a.join(' ');
}

} // namespace

QString toMarkup(const QTextDocument& doc)
{
    QString out;
    for (QTextBlock b = doc.begin(); b.isValid(); b = b.next()) {
        if (b != doc.begin()) out += '\n';
        for (auto it = b.begin(); !it.atEnd(); ++it) {
            const QTextFragment frag = it.fragment();
            if (!frag.isValid()) continue;
            QString text = frag.text();
            text.replace(QChar::LineSeparator, '\n');
            const QString attrs = spanAttributes(frag.charFormat());
            const QString escaped = text.toHtmlEscaped();
            out += attrs.isEmpty() ? escaped : QString("<span %1>%2</span>").arg(attrs, escaped);
        }
    }
    return out;
}

void setMarkup(QTextDocument& doc, const QString& markup)
{
    std::string plain;
    PangoAttrList* attrs = nullptr;
    // QTextDocument counts CRLF as one character, which would shift the ranges below.
    TextElement::ParseMarkup(QString(markup).remove('\r').toStdString(), plain, &attrs);
    doc.setPlainText(QString::fromUtf8(plain.data(), static_cast<qsizetype>(plain.size())));
    if (!attrs) return;

    // Pango indexes are UTF-8 byte offsets. Cursor positions are UTF-16 units.
    auto utf16Pos = [&](int byteOffset) {
        const int n = qBound(0, byteOffset, static_cast<int>(plain.size()));
        return static_cast<int>(QString::fromUtf8(plain.data(), n).size());
    };

    PangoAttrIterator* it = pango_attr_list_get_iterator(attrs);
    do {
        gint start = 0, end = 0;
        pango_attr_iterator_range(it, &start, &end);
        const int from = utf16Pos(start);
        const int to = utf16Pos(end);
        if (to <= from) continue;

        QTextCharFormat f;
        if (auto* w = pango_attr_iterator_get(it, PANGO_ATTR_WEIGHT))
            f.setFontWeight(reinterpret_cast<PangoAttrInt*>(w)->value);
        if (auto* s = pango_attr_iterator_get(it, PANGO_ATTR_STYLE))
            f.setFontItalic(reinterpret_cast<PangoAttrInt*>(s)->value != PANGO_STYLE_NORMAL);
        if (auto* u = pango_attr_iterator_get(it, PANGO_ATTR_UNDERLINE))
            f.setFontUnderline(reinterpret_cast<PangoAttrInt*>(u)->value != PANGO_UNDERLINE_NONE);
        if (auto* k = pango_attr_iterator_get(it, PANGO_ATTR_STRIKETHROUGH))
            f.setFontStrikeOut(reinterpret_cast<PangoAttrInt*>(k)->value != 0);
        if (auto* c = pango_attr_iterator_get(it, PANGO_ATTR_FOREGROUND)) {
            const PangoColor& pc = reinterpret_cast<PangoAttrColor*>(c)->color;
            QColor color(pc.red >> 8, pc.green >> 8, pc.blue >> 8);
            if (auto* a = pango_attr_iterator_get(it, PANGO_ATTR_FOREGROUND_ALPHA))
                color.setAlphaF(reinterpret_cast<PangoAttrInt*>(a)->value / 65535.0);
            f.setForeground(color);
        }
        if (f.properties().isEmpty()) continue;

        QTextCursor cur(&doc);
        cur.setPosition(from);
        cur.setPosition(to, QTextCursor::KeepAnchor);
        cur.mergeCharFormat(f);
    } while (pango_attr_iterator_next(it));
    pango_attr_iterator_destroy(it);
    pango_attr_list_unref(attrs);
}

} // namespace RichText
