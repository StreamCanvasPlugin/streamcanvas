// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Diego Lopes <diego95lopes@gmail.com>
//
// Headless console test for rich text: the markup parser, rendering, and the
// "text" / "text_markup" keys of the .ogt schema.

#include "element_text.h"
#include "script_test_util.h"
#include "title.h"
#include "uuid.h"

#include <cairo/cairo.h>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <string>

using script_test_util::Check;
using script_test_util::g_failures;

namespace {

struct Ink {
    int red{0}, white{0};
};

// Draws one white text element and counts red and white pixels.
Ink Draw(const std::string& text, bool rich, TextTransform transform = TextTransform::None)
{
    Title t;
    t.width = 600;
    t.height = 100;
    auto el = std::make_unique<TextElement>();
    el->SetId("text");
    el->SetBounds({0, 0, 600, 100});
    el->font.family = "Sans";
    el->font.size = 40;
    el->fill = Paint::Solid(1, 1, 1);
    el->text = text;
    el->richText = rich;
    el->textStyle.transform = transform;
    t.GetRoot()->AddChild(el.get());
    t.elements.push_back(std::move(el));
    t.state = TitleState::Visible;

    cairo_surface_t* s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 600, 100);
    cairo_t* cr = cairo_create(s);
    t.Render(cr);
    cairo_destroy(cr);
    cairo_surface_flush(s);

    Ink ink;
    const unsigned char* data = cairo_image_surface_get_data(s);
    const int stride = cairo_image_surface_get_stride(s);
    for (int y = 0; y < 100; ++y) {
        const auto* row = reinterpret_cast<const uint32_t*>(data + y * stride);
        for (int x = 0; x < 600; ++x) {
            const uint32_t r = (row[x] >> 16) & 0xff, g = (row[x] >> 8) & 0xff;
            if (r > 200 && g > 200) ++ink.white;
            if (r > 200 && g < 50) ++ink.red;
        }
    }
    cairo_surface_destroy(s);
    return ink;
}

bool Same(const Ink& a, const Ink& b)
{
    return a.red == b.red && a.white == b.white;
}

void TestParse()
{
    std::string plain;
    PangoAttrList* attrs = nullptr;
    Check(TextElement::ParseMarkup("a <b>b</b> &amp; c", plain, &attrs), "parse: valid markup");
    Check(plain == "a b & c", "parse: plain text has no tags or escapes");
    Check(attrs != nullptr, "parse: attributes returned");
    pango_attr_list_unref(attrs);

    Check(!TextElement::ParseMarkup("<b>AT&T</b>", plain, &attrs), "parse: unescaped & is an error");
    Check(plain == "<b>AT&T</b>" && attrs == nullptr, "parse: an error returns the raw value");

    Check(TextElement::ParseMarkup("<span size=\"xx-large\" font_family=\"Mono\">x</span>", plain, &attrs),
          "parse: size and font tags are accepted");
    GSList* list = pango_attr_list_get_attributes(attrs);
    Check(list == nullptr, "parse: size and font attributes are removed");
    g_slist_free_full(list, reinterpret_cast<GDestroyNotify>(pango_attribute_destroy));
    pango_attr_list_unref(attrs);
}

void TestRender()
{
    const Ink plain = Draw("Final score", false);
    Check(plain.white > 0 && plain.red == 0, "render: plain text uses the fill");

    const Ink colored = Draw("Final <span foreground=\"#ff0000\">score</span>", true);
    Check(colored.red > 0 && colored.white > 0, "render: the span is red and the rest uses the fill");

    Check(Draw("<b>Final score</b>", true).white > plain.white, "render: bold draws more ink");
    Check(Same(Draw("<b>AT&T</b>", true), Draw("<b>AT&T</b>", false)), "render: invalid markup is drawn literally");
    Check(Same(Draw("<span size=\"200%\">Final score</span>", true), plain), "render: size has no effect");
    Check(Same(Draw("é <span foreground=\"#ff0000\">abc</span>", true, TextTransform::Uppercase),
               Draw("é <span foreground=\"#ff0000\">ABC</span>", true)),
          "render: the case transform keeps span positions");
}

void TestSchema()
{
    namespace fs = std::filesystem;
    const std::string markup = "A &amp; <span weight=\"700\">B</span>";

    Title t;
    auto el = std::make_unique<TextElement>();
    el->SetId("text");
    el->text = markup;
    el->richText = true;
    nlohmann::json j = ogt::SerializeElement(el.get(), t.GetRoot());
    Check(j["text"] == "A & B" && j["text_markup"] == markup, "save: plain text and markup are written");

    auto parsed = ogt::ParseElement(j);
    auto* text = dynamic_cast<TextElement*>(parsed.get());
    Check(text && text->richText && text->text == markup, "load: markup is restored");

    j["text"] = "C < D";  // an older editor changed the text
    parsed = ogt::ParseElement(j);
    text = dynamic_cast<TextElement*>(parsed.get());
    Check(text && text->richText && text->text == "C &lt; D", "load: stale markup is replaced by the escaped text");

    el->richText = false;
    j = ogt::SerializeElement(el.get(), t.GetRoot());
    Check(j["text"] == markup && !j.contains("text_markup"), "save: plain elements have no text_markup");
    el->richText = true;

    const fs::path path = fs::temp_directory_path() / ("ogt-rich-text-" + uuid::GenerateV4() + ".ogt");
    t.GetRoot()->AddChild(el.get());
    t.elements.push_back(std::move(el));
    t.Save(path.string());
    {
        Title loaded = Title::Load(path.string());
        auto& l = static_cast<TextElement&>(loaded.GetById("text"));
        Check(l.richText && l.text == markup, "file: markup is the same after save and load");
    }
    fs::remove(path);
}

}  // namespace

int main()
{
    TestParse();
    TestRender();
    TestSchema();

    if (g_failures == 0) {
        std::printf("\nAll checks passed.\n");
        return 0;
    }
    std::fprintf(stderr, "\n%d check(s) FAILED.\n", g_failures);
    return 1;
}
