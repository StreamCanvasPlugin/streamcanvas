#include "McpTools.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <set>
#include <stdexcept>

#include <QByteArray>
#include <QDir>
#include <QFileInfo>
#include <QString>
#include <QUndoCommand>
#include <QUndoStack>

#include <cairo.h>

#include "engine/element_image.h"
#include "engine/element_text.h"
#include "engine/title.h"
#include "engine/visual_element.h"

#include "model/EditorTitle.h"
#include "model/TitleDocument.h"
#include "model/UndoCommands.h"

#ifndef APP_VERSION
#define APP_VERSION "0"
#endif

using json = nlohmann::json;

namespace {

constexpr const char* kLatestProtocol = "2025-06-18";
constexpr int kMaxTitleDim = 16384;

const char* const kInstructions =
    "This server edits one StreamCanvas title at a time (the open title; at the start it is "
    "an empty new title). To make several titles: new_title, build it, save_title with a path, "
    "then new_title again. open_title loads an existing .ogt file. "
    "Elements use the element schema of the .ogt title.json file. "
    "The x and y of an element are local to its parent. "
    "Colors are RGBA arrays with values from 0 to 1. "
    "Call get_element_template to see every field of an element type. "
    "Call render_preview to check the result. "
    "Each tool call is one undo step. "
    "The color of a text or QR code element is its fill. With no fill set, the element "
    "is invisible.";

const std::vector<std::string> kValidTypes = {"rectangle", "text", "image", "qr_code"};

[[noreturn]] void fail(const std::string& msg) { throw std::runtime_error(msg); }

std::string validTypesList()
{
    std::string s;
    for (const auto& t : kValidTypes) s += (s.empty() ? "" : ", ") + t;
    return s;
}

void checkType(const std::string& type)
{
    if (std::find(kValidTypes.begin(), kValidTypes.end(), type) == kValidTypes.end())
        fail("Invalid element type '" + type + "'. Valid types: " + validTypesList());
}

const json& requireArgObject(const json& args)
{
    if (!args.is_object()) fail("Tool arguments must be an object.");
    return args;
}

std::string requireString(const json& obj, const char* key)
{
    auto it = obj.find(key);
    if (it == obj.end() || !it->is_string())
        fail(std::string("'") + key + "' is required and must be a string.");
    return it->get<std::string>();
}

QColor parseHexColor(const json& v)
{
    if (!v.is_string()) fail("Each brand color must be a string like \"#rrggbb\" or \"#rrggbbaa\".");
    const QString q = QString::fromStdString(v.get<std::string>());
    bool ok = false;
    const uint val = (q.size() == 7 || q.size() == 9) && q[0] == '#' ? q.mid(1).toUInt(&ok, 16) : 0;
    if (!ok) fail("Invalid color '" + q.toStdString() + "'. Use \"#rrggbb\" or \"#rrggbbaa\".");
    if (q.size() == 7)
        return QColor((val >> 16) & 0xff, (val >> 8) & 0xff, val & 0xff);
    return QColor((val >> 24) & 0xff, (val >> 16) & 0xff, (val >> 8) & 0xff, val & 0xff);
}

std::string toHexColor(const QColor& c)
{
    return QString::asprintf("#%02x%02x%02x%02x", c.red(), c.green(), c.blue(), c.alpha())
        .toStdString();
}

// Float fields are stored as float in the engine; round so 0.8f prints as 0.8.
double clean(double v) { return std::round(v * 1e6) / 1e6; }

json animDefault(const AnimationDef& d)
{
    return {{"type", "none"}, {"easing", "linear"},
            {"duration", clean(d.duration)}, {"delay", clean(d.delay)}};
}

// SerializeElement leaves out every field that is at its default value. A
// template must show them all, so add each missing one, with its default taken
// from the freshly parsed element's own struct members.
void addTemplateDefaults(json& j, const VisualElement& el)
{
    auto def = [&](const char* k, json v) { if (!j.contains(k)) j[k] = std::move(v); };
    auto four = [](const float* a) {
        return json::array({clean(a[0]), clean(a[1]), clean(a[2]), clean(a[3])});
    };

    def("fill", nullptr);
    def("stroke", nullptr);
    def("corner_radius", clean(el.cornerRadius[0]));
    def("z_order", el.zOrder);
    def("stroke_width", clean(el.strokeWidth));
    def("opacity", clean(el.opacity));
    def("rotation", clean(el.GetRotation()));
    def("shear_x", clean(el.GetShearX()));
    def("shear_y", clean(el.GetShearY()));
    def("shadow", {{"enabled", el.shadow.enabled},
                   {"offset_x", clean(el.shadow.offsetX)},
                   {"offset_y", clean(el.shadow.offsetY)},
                   {"blur", clean(el.shadow.blur)},
                   {"color", four(el.shadow.color)}});
    def("anim_in", animDefault(el.inAnimation));
    def("anim_out", animDefault(el.outAnimation));
    def("data_anim_in", animDefault(el.dataInAnimation));
    def("data_anim_out", animDefault(el.dataOutAnimation));
    def("clip_children", el.clipChildren);
    def("fit_to_children", el.fitToChildren);
    def("children_padding", four(el.childrenPadding));

    if (const auto* te = dynamic_cast<const TextElement*>(&el)) {
        def("font_italic", te->font.isItalic);
        def("font_underline", te->font.isUnderline);
        def("font_strikethrough", te->font.isStrikethrough);
        def("auto_scale", te->textStyle.autoScale);
        def("text_align_x", "left");
        def("text_align_y", "top");
        def("ellipsize", "none");
        def("wrap", "word");
        def("text_transform", "none");
        def("line_spacing", clean(te->textStyle.lineSpacing));
        def("letter_spacing", clean(te->textStyle.letterSpacing));
    } else if (const auto* ie = dynamic_cast<const ImageElement*>(&el)) {
        def("image_path", ie->imagePath);
        def("scale_mode", "stretch");
        def("image_tile_scale", clean(ie->imageTileScale));
    }
}

const char* const kTemplateNotes =
    "Allowed values. anim_in/anim_out/data_anim_in/data_anim_out: 'type' is one of none, fade, "
    "slide_up, slide_down, slide_left, slide_right, scale_in, wipe_up, wipe_down, wipe_left, "
    "wipe_right; 'easing' is one of linear, ease_in, ease_out, ease_in_out, ease_in_cubic, "
    "ease_out_cubic, ease_in_out_cubic, ease_in_expo, ease_out_expo, ease_in_out_expo, "
    "ease_in_back, ease_out_back, ease_in_out_back, ease_in_elastic, ease_out_elastic, "
    "ease_in_out_elastic; 'duration' and 'delay' are seconds; type none disables the animation. "
    "fill and stroke (null = none): a solid color [r,g,b,a] with values 0..1, or a linear gradient "
    "{type:'linear', x0,y0,x1,y1 (0..1 of the element), stops:[{offset:0..1, color:[r,g,b,a]}]}, or a "
    "radial gradient {type:'radial', cx0,cy0,r0 (focus), cx1,cy1,r1, stops:[...]}, or an image path "
    "string. corner_radius is one number or [topLeft, topRight, bottomRight, bottomLeft]. "
    "text_align_x: left, center, right, justify. text_align_y: top, middle, bottom. ellipsize: "
    "none, start, middle, end. wrap: word, char, word_char. text_transform: none, capitalize, "
    "uppercase, lowercase. font_weight: thin, ultralight, semilight, light, book, normal, medium, "
    "semibold, bold, ultrabold, heavy, ultraheavy. scale_mode (image): stretch, contain, cover, "
    "fit_width, fit_height, none, tile. Rotation is in degrees. Fields at their default value are "
    "omitted when an element is read back.";

json textContent(const json& value)
{
    return json::array({{{"type", "text"},
                         {"text", value.dump(2, ' ', false, json::error_handler_t::replace)}}});
}

json rpcError(const json& id, int code, const std::string& message)
{
    return {{"jsonrpc", "2.0"}, {"id", id}, {"error", {{"code", code}, {"message", message}}}};
}

json rpcResult(const json& id, json result)
{
    return {{"jsonrpc", "2.0"}, {"id", id}, {"result", std::move(result)}};
}

}  // namespace

// ─────────────────────────────────────────────────────────────────────────────
// Construction and tool registry
// ─────────────────────────────────────────────────────────────────────────────

McpTools::McpTools(TitleDocument* doc, EditorTitle* editorTitle, QObject* parent)
    : QObject(parent), m_doc(doc), m_editorTitle(editorTitle)
{
    registerTools();
}

void McpTools::registerTools()
{
    auto add = [this](std::string name, std::string description, const char* schema,
                      json (McpTools::*fn)(const json&)) {
        m_tools.push_back({std::move(name), std::move(description), json::parse(schema),
                           [this, fn](const json& a) { return (this->*fn)(a); }});
    };

    add("get_title",
        "Returns the open title: name, file path (null if never saved), width and height in pixels, "
        "brand colors, whether it has unsaved changes, and every element. Elements are listed in "
        "storage order and use the .ogt element JSON (id, type, x, y, w, h, parent, fill, ...). "
        "An element with a 'parent' field is positioned relative to that parent. "
        "Call this first to see what exists before editing.",
        R"({"type":"object","properties":{},"additionalProperties":false})",
        &McpTools::toolGetTitle);

    add("new_title",
        "Starts a new empty title and closes the open one. Defaults: name 'new_title', 1920x1080 pixels. "
        "Refused if the open title has unsaved changes, unless discard_changes is true: save it first with "
        "save_title if you want to keep it. Returns the new title summary.",
        R"({"type":"object","properties":{
            "name":{"type":"string"},
            "width":{"type":"integer","minimum":1,"maximum":16384,"default":1920},
            "height":{"type":"integer","minimum":1,"maximum":16384,"default":1080},
            "discard_changes":{"type":"boolean","default":false}},
            "additionalProperties":false})",
        &McpTools::toolNewTitle);

    add("open_title",
        "Opens a .ogt title file and closes the open one. 'path' may be relative to the working "
        "directory of the server. Refused if the open title has unsaved changes, unless discard_changes "
        "is true. Returns the title summary, plus 'load_diagnostic' when the file came from a newer "
        "version of the format.",
        R"({"type":"object","properties":{"path":{"type":"string"},
            "discard_changes":{"type":"boolean","default":false}},
            "required":["path"],"additionalProperties":false})",
        &McpTools::toolOpenTitle);

    add("save_title",
        "Saves the open title as a .ogt file. With 'path' it saves to that file ('.ogt' is added unless "
        "the path already ends in .ogt, so 'title.v2' becomes 'title.v2.ogt') and the title is then "
        "associated with it. An existing file other than the title's own file is not overwritten unless "
        "'overwrite' is true. Without 'path' it saves to the file the title was opened from or last "
        "saved to; that is an error for a title never saved. Returns the absolute path.",
        R"({"type":"object","properties":{"path":{"type":"string"},
            "overwrite":{"type":"boolean","default":false}},"additionalProperties":false})",
        &McpTools::toolSaveTitle);

    add("get_element_template",
        "Returns the full JSON of a new element of the given type with every field at its default "
        "value. Use it to learn which fields exist and their formats before calling add_elements "
        "or update_element. Valid types: rectangle, text, image, qr_code.",
        R"({"type":"object","properties":{"type":{"type":"string",
            "enum":["rectangle","text","image","qr_code"]}},
            "required":["type"],"additionalProperties":false})",
        &McpTools::toolGetElementTemplate);

    add("set_title_properties",
        "Changes title-level settings. All fields are optional, but at least one must be given. "
        "'name' is the title name. 'width' and 'height' are the canvas size in pixels (positive "
        "integers, at most 16384). 'brand_colors' replaces the list of brand colors; each color is "
        "a string \"#rrggbb\" or \"#rrggbbaa\". Returns the new title summary without elements.",
        R"({"type":"object","properties":{
            "name":{"type":"string"},
            "width":{"type":"integer","minimum":1,"maximum":16384},
            "height":{"type":"integer","minimum":1,"maximum":16384},
            "brand_colors":{"type":"array","items":{"type":"string"}}},
            "additionalProperties":false})",
        &McpTools::toolSetTitleProperties);

    add("add_elements",
        "Adds one or more elements to the title in a single undo step. Each item is an element "
        "JSON object (see get_element_template) and must have a valid 'type' (rectangle, text, "
        "image, qr_code). Missing fields get defaults: 'id' is generated (for example text_1), "
        "'z_order' goes on top of everything (higher z_order draws in front), x/y/w/h default to "
        "0, 0, 200, 80. 'parent' may name an existing element or an element earlier in the same "
        "call; x and y are then relative to that parent. Colors such as 'fill' are RGBA arrays "
        "with values from 0 to 1, for example [1,0,0,1]. The whole call is rejected if any item "
        "is invalid. Returns the ids in order. The last added element becomes the selection in "
        "the editor.",
        R"({"type":"object","properties":{"elements":{"type":"array","minItems":1,
            "items":{"type":"object","properties":{
              "type":{"type":"string","enum":["rectangle","text","image","qr_code"]},
              "id":{"type":"string"},"parent":{"type":"string"}},
              "required":["type"],"additionalProperties":true}}},
            "required":["elements"],"additionalProperties":false})",
        &McpTools::toolAddElements);

    add("update_element",
        "Edits one existing element in a single undo step. 'patch' is an RFC 7396 JSON merge patch "
        "applied to the element JSON: keys you give replace the old values, nested objects are "
        "merged, and a key set to null is removed (reset to its default). Arrays such as 'fill' are "
        "replaced as a whole. Special keys: 'parent' moves the element under another element "
        "(a string id; null or \"\" moves it to the top level) and keeps its position on screen; "
        "'id' renames it. 'type' cannot be changed: delete the element and add a new one. "
        "Returns the full element JSON after the edit.",
        R"({"type":"object","properties":{"id":{"type":"string"},
            "patch":{"type":"object"}},
            "required":["id","patch"],"additionalProperties":false})",
        &McpTools::toolUpdateElement);

    add("delete_elements",
        "Deletes elements by id in a single undo step. The children of a deleted element are "
        "deleted too, because a child cannot exist without its parent. Returns every id that was "
        "deleted, including those children. The call is rejected if any id does not exist.",
        R"({"type":"object","properties":{"ids":{"type":"array","minItems":1,
            "items":{"type":"string"}}},"required":["ids"],"additionalProperties":false})",
        &McpTools::toolDeleteElements);

    add("undo",
        "Undoes the last edit step (the user's or one made through these tools). Returns whether "
        "more undo or redo steps are available and their labels.",
        R"({"type":"object","properties":{},"additionalProperties":false})",
        &McpTools::toolUndo);

    add("redo",
        "Redoes the last undone edit step. Returns whether more undo or redo steps are available "
        "and their labels.",
        R"({"type":"object","properties":{},"additionalProperties":false})",
        &McpTools::toolRedo);

    add("render_preview",
        "Renders the current title to a PNG image so you can check how it looks. The title is shown "
        "fully visible with no animation, on a transparent background. If the title is wider or taller "
        "than 'max_width' (default 960 pixels) the image is scaled down to fit; it is never scaled up.",
        R"({"type":"object","properties":{"max_width":{"type":"integer","minimum":1,
            "maximum":16384,"default":960}},"additionalProperties":false})",
        &McpTools::toolRenderPreview);
}

// ─────────────────────────────────────────────────────────────────────────────
// JSON-RPC dispatch
// ─────────────────────────────────────────────────────────────────────────────

std::optional<json> McpTools::handle(const json& request)
{
    if (!request.is_object()) return rpcError(nullptr, -32600, "Invalid Request");
    // A message with result/error and no method is a response to a server request.
    if (!request.contains("method") && (request.contains("result") || request.contains("error")))
        return std::nullopt;
    if (!request.contains("method") || !request["method"].is_string()) {
        const bool idOk = request.contains("id")
            && (request["id"].is_string() || request["id"].is_number_integer());
        return rpcError(idOk ? request["id"] : json(nullptr), -32600, "Invalid Request");
    }
    if (!request.contains("id")) return std::nullopt;   // notification
    if (!request["id"].is_string() && !request["id"].is_number_integer())
        return rpcError(nullptr, -32600, "Invalid Request: id must be a string or an integer");

    const json id = request["id"];
    const std::string method = request["method"].get<std::string>();
    const json params = request.contains("params") ? request["params"] : json::object();

    if (method == "initialize") {
        std::string version = kLatestProtocol;
        if (params.is_object() && params.contains("protocolVersion") &&
            params["protocolVersion"].is_string()) {
            const std::string v = params["protocolVersion"].get<std::string>();
            if (v == "2025-06-18" || v == "2025-03-26") version = v;
        }
        return rpcResult(id, {{"protocolVersion", version},
                              {"capabilities", {{"tools", json::object()}}},
                              {"serverInfo", {{"name", "streamcanvas-editor"},
                                              {"version", APP_VERSION}}},
                              {"instructions", kInstructions}});
    }

    if (method == "ping") return rpcResult(id, json::object());

    if (method == "tools/list") {
        json tools = json::array();
        for (const Tool& t : m_tools)
            tools.push_back({{"name", t.name},
                             {"description", t.description},
                             {"inputSchema", t.inputSchema}});
        return rpcResult(id, {{"tools", tools}});
    }

    if (method == "tools/call") {
        if (!params.is_object() || !params.contains("name") || !params["name"].is_string())
            return rpcError(id, -32602, "Invalid params: 'name' is required");
        const std::string name = params["name"].get<std::string>();
        const Tool* tool = nullptr;
        for (const Tool& t : m_tools)
            if (t.name == name) { tool = &t; break; }
        if (!tool) return rpcError(id, -32602, "Unknown tool: " + name);

        json args = params.contains("arguments") ? params["arguments"] : json::object();
        if (args.is_null()) args = json::object();
        if (!args.is_object()) return rpcError(id, -32602, "Invalid params: 'arguments' must be an object");

        try {
            return rpcResult(id, {{"content", tool->run(args)}});
        } catch (const std::exception& e) {
            return rpcResult(id, {{"content", json::array({{{"type", "text"},
                                                            {"text", std::string(e.what())}}})},
                                  {"isError", true}});
        }
    }

    return rpcError(id, -32601, "Method not found: " + method);
}

// ─────────────────────────────────────────────────────────────────────────────
// Helpers
// ─────────────────────────────────────────────────────────────────────────────

int McpTools::elementIndex(const std::string& id) const
{
    const Title& t = m_doc->title();
    for (int i = 1; i < (int)t.elements.size(); ++i)
        if (t.elements[i]->GetId() == id) return i;
    return -1;
}

json McpTools::elementJson(const std::string& id) const
{
    const int i = elementIndex(id);
    if (i < 0) fail("Element not found: " + id);
    const auto* ve = dynamic_cast<const VisualElement*>(m_doc->title().elements[i].get());
    if (!ve) fail("Element is not renderable: " + id);
    return TitleDocument::elementToJson(*ve);
}

json McpTools::titleSummary(bool withElements) const
{
    const Title& t = m_doc->title();
    json colors = json::array();
    for (const QColor& c : m_doc->brandColors()) colors.push_back(toHexColor(c));
    json out = {{"name", m_doc->titleName().toStdString()},
                {"width", t.width},
                {"height", t.height},
                {"brand_colors", colors},
                {"modified", m_doc->isModified()},
                {"path", m_doc->filePath().isEmpty() ? json(nullptr)
                                                     : json(m_doc->filePath().toStdString())}};
    if (withElements) {
        json els = json::array();
        for (size_t i = 1; i < t.elements.size(); ++i)
            if (const auto* ve = dynamic_cast<const VisualElement*>(t.elements[i].get()))
                els.push_back(TitleDocument::elementToJson(*ve));
        out["elements"] = els;
    }
    return out;
}

json McpTools::undoState() const
{
    const QUndoStack* s = m_doc->undoStack();
    return {{"can_undo", s->canUndo()},
            {"can_redo", s->canRedo()},
            {"undo_text", s->undoText().toStdString()},
            {"redo_text", s->redoText().toStdString()}};
}

void McpTools::runMacro(const QString& name, const std::function<void()>& fn)
{
    QUndoStack* stack = m_doc->undoStack();
    const int before = stack->index();
    stack->beginMacro(name);
    try {
        fn();
    } catch (...) {
        // Last line of defence: tools validate before beginMacro, so this should
        // not run. If it does, the undo leaves a redo entry for the failed step.
        stack->endMacro();
        if (stack->index() > before) stack->undo();   // leave no partial state
        throw;
    }
    stack->endMacro();
}

// ─────────────────────────────────────────────────────────────────────────────
// Tools
// ─────────────────────────────────────────────────────────────────────────────

json McpTools::toolGetTitle(const json&)
{
    return textContent(titleSummary(true));
}

namespace {

void requireSaved(const TitleDocument& doc, const json& args)
{
    if (doc.isModified() && !args.value("discard_changes", false))
        fail("The open title has unsaved changes. Save it with save_title first, or pass "
             "discard_changes: true to throw them away.");
}

void checkDiscardFlag(const json& args)
{
    if (args.contains("discard_changes") && !args["discard_changes"].is_boolean())
        fail("'discard_changes' must be a boolean.");
}

}  // namespace

json McpTools::toolNewTitle(const json& args)
{
    requireArgObject(args);
    checkDiscardFlag(args);
    QString name;
    if (args.contains("name")) {
        if (!args["name"].is_string()) fail("'name' must be a string.");
        name = QString::fromStdString(args["name"].get<std::string>());
    }
    auto dim = [&](const char* key) {
        if (!args.contains(key)) return 0;
        const json& v = args[key];
        if (!v.is_number_integer() || v.get<long long>() < 1 || v.get<long long>() > kMaxTitleDim)
            fail(std::string("'") + key + "' must be an integer from 1 to " +
                 std::to_string(kMaxTitleDim) + ".");
        return v.get<int>();
    };
    const int width = dim("width"), height = dim("height");
    requireSaved(*m_doc, args);

    m_doc->reset(name, width, height);   // not undoable, not modified
    return textContent(titleSummary(false));
}

json McpTools::toolOpenTitle(const json& args)
{
    requireArgObject(args);
    checkDiscardFlag(args);
    const std::string path = requireString(args, "path");
    if (path.empty()) fail("'path' must not be empty.");
    requireSaved(*m_doc, args);

    const QString abs = QFileInfo(QString::fromStdString(path)).absoluteFilePath();
    if (!m_doc->load(abs)) fail("Could not open " + abs.toStdString() + ": " + m_doc->lastError().toStdString());

    json out = titleSummary(false);
    const auto& diag = m_doc->lastLoadDiagnostic();
    if (diag.severity != Title::LoadDiagnostic::Severity::None)
        out["load_diagnostic"] = {{"severity", diag.severity == Title::LoadDiagnostic::Severity::Warning
                                                   ? "warning" : "info"},
                                  {"message", diag.message}};
    return textContent(out);
}

json McpTools::toolSaveTitle(const json& args)
{
    requireArgObject(args);
    bool ok = false;
    if (args.contains("path")) {
        if (!args["path"].is_string() || args["path"].get<std::string>().empty())
            fail("'path' must be a non-empty string.");
        if (args.contains("overwrite") && !args["overwrite"].is_boolean())
            fail("'overwrite' must be a boolean.");
        QString abs = QFileInfo(QString::fromStdString(args["path"].get<std::string>())).absoluteFilePath();
        if (QFileInfo(abs).suffix().compare("ogt", Qt::CaseInsensitive) != 0) abs += ".ogt";
        const QFileInfo target(abs);
        const bool isOwnFile = !m_doc->filePath().isEmpty() &&
                               target.canonicalFilePath() == QFileInfo(m_doc->filePath()).canonicalFilePath();
        if (target.exists() && !isOwnFile && !args.value("overwrite", false))
            fail("File exists; pass overwrite: true to replace " + abs.toStdString());
        ok = m_doc->saveAs(abs);
    } else {
        if (m_doc->filePath().isEmpty())
            fail("This title has never been saved. Give 'path' to say where to save it.");
        ok = m_doc->save();
    }
    if (!ok) fail("Could not save: " + m_doc->lastError().toStdString());
    return textContent({{"path", m_doc->filePath().toStdString()}});
}

json McpTools::toolGetElementTemplate(const json& args)
{
    requireArgObject(args);
    const std::string type = requireString(args, "type");
    checkType(type);
    auto el = ogt::ParseElement({{"type", type}, {"id", "template"}});
    json out = ogt::SerializeElement(el.get(), m_doc->title().GetRoot());
    addTemplateDefaults(out, *el);
    json content = textContent(out);
    content.push_back({{"type", "text"}, {"text", kTemplateNotes}});
    return content;
}

json McpTools::toolSetTitleProperties(const json& args)
{
    requireArgObject(args);
    const Title& t = m_doc->title();

    std::optional<QString> name;
    std::optional<int> width, height;
    std::optional<QList<QColor>> colors;

    if (args.contains("name")) {
        if (!args["name"].is_string()) fail("'name' must be a string.");
        name = QString::fromStdString(args["name"].get<std::string>());
    }
    auto dim = [&](const char* key) -> std::optional<int> {
        if (!args.contains(key)) return std::nullopt;
        const json& v = args[key];
        if (!v.is_number_integer() || v.get<long long>() < 1 || v.get<long long>() > kMaxTitleDim)
            fail(std::string("'") + key + "' must be an integer from 1 to " +
                 std::to_string(kMaxTitleDim) + ".");
        return v.get<int>();
    };
    width = dim("width");
    height = dim("height");
    if (args.contains("brand_colors")) {
        if (!args["brand_colors"].is_array()) fail("'brand_colors' must be an array of strings.");
        QList<QColor> list;
        for (const json& c : args["brand_colors"]) list.append(parseHexColor(c));
        colors = list;
    }
    if (!name && !width && !height && !colors)
        fail("Give at least one of: name, width, height, brand_colors.");

    runMacro("Set title properties", [&] {
        QUndoStack* stack = m_doc->undoStack();
        if (name) stack->push(new SetTitleNameCmd(m_doc, *name));
        if (width || height)
            stack->push(new SetTitleDimensionsCmd(m_doc, width.value_or(t.width),
                                                  height.value_or(t.height)));
        if (colors) stack->push(new SetBrandColorsCmd(m_doc, *colors));
    });
    return textContent(titleSummary(false));
}

json McpTools::toolAddElements(const json& args)
{
    requireArgObject(args);
    if (!args.contains("elements") || !args["elements"].is_array() || args["elements"].empty())
        fail("'elements' is required and must be a non-empty array.");

    const Title& t = m_doc->title();
    std::set<std::string> taken;   // ids in the document, plus every explicit id in this call
    for (size_t i = 1; i < t.elements.size(); ++i) taken.insert(t.elements[i]->GetId());
    {
        int k = 0;
        for (const json& src : args["elements"]) {
            if (src.is_object() && src.contains("id") && src["id"].is_string() &&
                !src["id"].get<std::string>().empty()) {
                const std::string id = src["id"].get<std::string>();
                if (id == "__root" || !taken.insert(id).second)
                    fail("elements[" + std::to_string(k) + "]: id '" + id + "' is already used.");
            }
            ++k;
        }
    }
    const int baseZ = std::max(0, (int)t.elements.size() - 1);

    std::vector<json> items;
    int n = 0;
    for (const json& src : args["elements"]) {
        const std::string where = "elements[" + std::to_string(n) + "]: ";
        try {
            if (!src.is_object()) fail("must be an object.");
            json j = src;
            if (!j.contains("type") || !j["type"].is_string()) fail("'type' is required.");
            const std::string type = j["type"].get<std::string>();
            checkType(type);

            if (j.contains("id")) {
                if (!j["id"].is_string() || j["id"].get<std::string>().empty())
                    fail("'id' must be a non-empty string.");   // uniqueness checked above
            } else {
                const std::string prefix = TitleDocument::idPrefixForType(type);
                // Next number after the document's highest, skipping ids taken earlier in this call.
                int num = std::stoi(m_doc->nextElementId(prefix).substr(prefix.size()));
                while (taken.count(prefix + std::to_string(num))) ++num;
                j["id"] = prefix + std::to_string(num);
                taken.insert(j["id"].get<std::string>());
            }

            if (j.contains("parent")) {
                if (!j["parent"].is_string() || j["parent"].get<std::string>().empty())
                    fail("'parent' must be a non-empty string id.");
                const std::string p = j["parent"].get<std::string>();
                const bool known = elementIndex(p) >= 0 ||
                    std::any_of(items.begin(), items.end(),
                                [&](const json& e) { return e["id"] == p; });
                if (!known) fail("parent '" + p + "' does not exist.");
            }

            if (!j.contains("z_order")) j["z_order"] = baseZ + n;
            if (!j.contains("x")) j["x"] = 0;
            if (!j.contains("y")) j["y"] = 0;
            if (!j.contains("w")) j["w"] = 200;
            if (!j.contains("h")) j["h"] = 80;

            ogt::ParseElement(j);   // throws on malformed field values
            items.push_back(std::move(j));
        } catch (const std::exception& e) {
            fail(where + e.what());
        }
        ++n;
    }

    json ids = json::array();
    runMacro("Add elements", [&] {
        for (const json& j : items) {
            ids.push_back(j["id"]);
            m_doc->undoStack()->push(new AddElementCmd(m_doc, j));
        }
    });

    const int idx = elementIndex(items.back()["id"].get<std::string>());
    if (idx >= 1) m_editorTitle->setSelection({SelectionId::Level::Element, idx});
    return textContent({{"ids", ids}});
}

json McpTools::toolUpdateElement(const json& args)
{
    requireArgObject(args);
    const std::string id = requireString(args, "id");
    if (!args.contains("patch") || !args["patch"].is_object()) fail("'patch' is required and must be an object.");
    const json& patch = args["patch"];

    const int idx = elementIndex(id);
    if (idx < 0) fail("Element not found: " + id);
    const auto* el = dynamic_cast<const VisualElement*>(m_doc->title().elements[idx].get());
    if (!el) fail("Element is not renderable: " + id);

    const json current = TitleDocument::elementToJson(*el);

    if (patch.contains("type") && patch["type"] != current["type"])
        fail("The type of an element cannot be changed. Delete it and add a new element.");

    // Field changes. Checked here so a bad patch is rejected before anything changes.
    json body = patch;
    body.erase("id"); body.erase("parent"); body.erase("type");
    json merged = current;
    merged.merge_patch(body);
    if (!body.empty()) ogt::ParseElement(merged);   // throws on bad JSON

    // Reparent
    bool reparent = false;
    std::string newParent;
    if (patch.contains("parent")) {
        const json& pv = patch["parent"];
        if (!pv.is_null() && !pv.is_string()) fail("'parent' must be a string id, null or \"\".");
        newParent = pv.is_string() ? pv.get<std::string>() : std::string();
        const IElement* cur = el->GetParent();
        const std::string curParent = (cur && cur->GetId() != "__root") ? cur->GetId() : std::string();
        if (!newParent.empty()) {
            if (newParent == id) fail("An element cannot be its own parent.");
            const int pi = elementIndex(newParent);
            if (pi < 0) fail("parent '" + newParent + "' does not exist.");
            for (const IElement* a = m_doc->title().elements[pi]->GetParent(); a; a = a->GetParent())
                if (a == el) fail("parent '" + newParent + "' is a descendant of '" + id + "'.");
        }
        reparent = newParent != curParent;
    }

    // Rename
    std::string finalId = id;
    if (patch.contains("id")) {
        if (!patch["id"].is_string() || patch["id"].get<std::string>().empty())
            fail("'id' must be a non-empty string.");
        const std::string newId = patch["id"].get<std::string>();
        if (newId != id) {
            if (newId == "__root" || elementIndex(newId) >= 0) fail("id '" + newId + "' is already used.");
            finalId = newId;
        }
    }

    // After a reparent, x/y equal to the old local values still mean "local to the new
    // parent", so any field in the patch must be applied (a no-op is dropped below).
    const bool fieldsChange = reparent ? !body.empty() : merged != current;
    if (fieldsChange || reparent || finalId != id) {
        runMacro("Edit element", [&] {
            QUndoStack* stack = m_doc->undoStack();
            // Reparent first: x and y in the patch are local to the NEW parent.
            if (reparent) stack->push(new SetElementParentCmd(m_doc, id, newParent));
            if (fieldsChange) {
                // Re-read the element after the reparent so the patch applies on top of its
                // position under the new parent.
                const json cur2 = elementJson(id);
                json merged2 = cur2;
                merged2.merge_patch(body);
                if (merged2 != cur2) stack->push(new ReplaceElementCmd(m_doc, id, merged2));
            }
            // Rename last so the commands above still find the element by its old id.
            if (finalId != id) stack->push(new SetElementIdCmd(m_doc, id, finalId));
        });
    }
    return textContent(elementJson(finalId));
}

json McpTools::toolDeleteElements(const json& args)
{
    requireArgObject(args);
    if (!args.contains("ids") || !args["ids"].is_array() || args["ids"].empty())
        fail("'ids' is required and must be a non-empty array of strings.");

    std::vector<std::string> requested;
    for (const json& v : args["ids"]) {
        if (!v.is_string()) fail("'ids' must contain only strings.");
        const std::string id = v.get<std::string>();
        if (elementIndex(id) < 0) fail("Element not found: " + id);
        if (std::find(requested.begin(), requested.end(), id) == requested.end())
            requested.push_back(id);
    }

    // RemoveElementCmd removes an element with all its descendants. Work out the
    // full list (descendants first) only to report it.
    std::vector<std::string> order;
    std::set<std::string> seen;
    std::function<void(const IElement*)> visit = [&](const IElement* e) {
        for (const IElement* c : e->GetChildren()) visit(c);
        if (seen.insert(e->GetId()).second) order.push_back(e->GetId());
    };
    for (const std::string& id : requested)
        visit(m_doc->title().elements[elementIndex(id)].get());

    runMacro("Delete elements", [&] {
        // Built one at a time, so a requested id already removed with its parent
        // gives a command that does nothing.
        for (const std::string& id : requested)
            m_doc->undoStack()->push(new RemoveElementCmd(m_doc, id));
    });
    return textContent({{"deleted", order}});
}

json McpTools::toolUndo(const json&)
{
    if (!m_doc->undoStack()->canUndo()) fail("Nothing to undo.");
    m_doc->undoStack()->undo();
    return textContent(undoState());
}

json McpTools::toolRedo(const json&)
{
    if (!m_doc->undoStack()->canRedo()) fail("Nothing to redo.");
    m_doc->undoStack()->redo();
    return textContent(undoState());
}

json McpTools::toolRenderPreview(const json& args)
{
    requireArgObject(args);
    int maxWidth = 960;
    if (args.contains("max_width")) {
        const json& v = args["max_width"];
        if (!v.is_number_integer() || v.get<long long>() < 1 || v.get<long long>() > kMaxTitleDim)
            fail("'max_width' must be an integer from 1 to " + std::to_string(kMaxTitleDim) + ".");
        maxWidth = v.get<int>();
    }

    Title& t = m_doc->title();
    if (t.width < 1 || t.height < 1) fail("The title has no size.");
    const double scale = std::min({double(maxWidth) / t.width, double(maxWidth) / t.height, 1.0});
    const int outW = std::max(1, (int)std::lround(t.width * scale));
    const int outH = std::max(1, (int)std::lround(t.height * scale));

    cairo_surface_t* surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, outW, outH);
    cairo_t* cr = cairo_create(surface);
    if (cairo_status(cr) != CAIRO_STATUS_SUCCESS) {
        cairo_destroy(cr);
        cairo_surface_destroy(surface);
        fail("Could not create the render surface.");
    }

    cairo_save(cr);
    cairo_set_operator(cr, CAIRO_OPERATOR_CLEAR);
    cairo_paint(cr);
    cairo_restore(cr);
    cairo_scale(cr, scale, scale);

    // Same state the canvas sets before every static render, so this does not
    // change what the canvas shows.
    t.state = TitleState::Visible;
    t.timer = 1e9;
    cairo_set_antialias(cr, CAIRO_ANTIALIAS_BEST);
    t.Render(cr);
    cairo_surface_flush(surface);

    std::string png;
    const cairo_status_t st = cairo_surface_write_to_png_stream(
        surface,
        [](void* closure, const unsigned char* data, unsigned int length) {
            static_cast<std::string*>(closure)->append(reinterpret_cast<const char*>(data), length);
            return CAIRO_STATUS_SUCCESS;
        },
        &png);
    cairo_destroy(cr);
    cairo_surface_destroy(surface);
    if (st != CAIRO_STATUS_SUCCESS) fail("PNG encoding failed.");

    const std::string b64 =
        QByteArray(png.data(), (qsizetype)png.size()).toBase64().toStdString();
    return json::array(
        {{{"type", "image"}, {"data", b64}, {"mimeType", "image/png"}},
         {{"type", "text"},
          {"text", "Preview " + std::to_string(outW) + "x" + std::to_string(outH) +
                       " pixels (title is " + std::to_string(t.width) + "x" +
                       std::to_string(t.height) + ")."}}});
}
