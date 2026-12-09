#pragma once

#include <QString>

class QTextDocument;

// Conversion between Pango markup (TextElement::text with richText on) and a
// QTextDocument. Only weight, style, underline, strikethrough and foreground
// color (with alpha) are handled.
namespace RichText {

// Writes <span> tags for explicitly set character properties. Blocks are joined with '\n'.
QString toMarkup(const QTextDocument& doc);

// Replaces the content of `doc`. Invalid markup is loaded as plain text.
// The caller blocks the signals of the owning editor.
void setMarkup(QTextDocument& doc, const QString& markup);

} // namespace RichText
