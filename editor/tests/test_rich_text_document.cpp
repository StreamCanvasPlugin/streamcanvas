// Console test for the conversion between Pango markup and QTextDocument.

#include "engine/element_text.h"
#include "model/RichText.h"

#include <QGuiApplication>
#include <QTextCursor>
#include <QTextDocument>
#include <cstdio>

namespace {

int failures = 0;

void check(bool ok, const char* what)
{
    std::printf("%s: %s\n", ok ? "ok" : "FAIL", what);
    if (!ok) ++failures;
}

void roundTrip(const QString& markup, const char* what)
{
    QTextDocument doc;
    RichText::setMarkup(doc, markup);
    const QString out = RichText::toMarkup(doc);
    check(out == markup, what);
    if (out != markup) std::printf("  in:  %s\n  out: %s\n", qPrintable(markup), qPrintable(out));
}

QTextCharFormat formatAt(QTextDocument& doc, int position)
{
    QTextCursor c(&doc);
    c.setPosition(position + 1); // charFormat() describes the character before the cursor
    return c.charFormat();
}

} // namespace

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);

    roundTrip("", "empty text");
    roundTrip("Final score", "no formatting gives no tags");
    roundTrip("A &amp; B &lt;c&gt; &quot;d&quot;", "escaped characters");
    roundTrip("a <span weight=\"700\">b</span> c", "weight");
    roundTrip("<span style=\"italic\" underline=\"single\" strikethrough=\"true\">x</span>", "italic, underline, strikethrough");
    roundTrip("<span weight=\"400\" style=\"normal\" underline=\"none\" strikethrough=\"false\">x</span>",
              "explicit off values");
    roundTrip("<span foreground=\"#ff0000\">r</span><span foreground=\"#00ff00\" fgalpha=\"32896\">g</span>",
              "color and alpha");
    roundTrip("one\n<span weight=\"700\">two</span>\n\nfour", "several lines");
    roundTrip("ação 🎉 <span weight=\"700\">é🎉x</span> fim", "non-ASCII text");

    QTextDocument doc;
    RichText::setMarkup(doc, "🎉é<b>X</b>y");
    check(formatAt(doc, 3).fontWeight() == 700, "the format starts at the right character");
    check(!formatAt(doc, 2).hasProperty(QTextFormat::FontWeight) &&
              !formatAt(doc, 4).hasProperty(QTextFormat::FontWeight),
          "the neighbors have no format");

    RichText::setMarkup(doc, "a\r\n<b>b</b>");
    check(RichText::toMarkup(doc) == "a\n<span weight=\"700\">b</span>", "CRLF");

    RichText::setMarkup(doc, "<b>AT&T</b>");
    check(doc.toPlainText() == "<b>AT&T</b>", "invalid markup loads as plain text");
    std::string plain;
    check(TextElement::ParseMarkup(RichText::toMarkup(doc).toStdString(), plain, nullptr) && plain == "<b>AT&T</b>",
          "invalid markup is escaped when written");

    RichText::setMarkup(doc, "new");
    check(RichText::toMarkup(doc) == "new", "loading replaces the old formats");

    std::printf("%d failure(s)\n", failures);
    return failures ? 1 : 0;
}
