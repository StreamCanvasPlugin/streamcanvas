// Console test for the MCP tool dispatcher. No network: requests are passed
// straight to McpTools::handle() against a real TitleDocument.

#include "mcp/McpTools.h"
#include "model/EditorTitle.h"
#include "model/TitleDocument.h"
#include "model/UndoCommands.h"

#include <QByteArray>
#include <QGuiApplication>
#include <array>
#include <cmath>
#include <cstdio>
#include <string>

using json = nlohmann::json;

namespace {

int failures = 0;

void check(bool ok, const char* what)
{
    std::printf("%s: %s\n", ok ? "ok" : "FAIL", what);
    if (!ok) ++failures;
}

struct Fixture {
    TitleDocument doc;
    EditorTitle sel{&doc};
    McpTools tools{&doc, &sel};
    int nextId = 1;

    json rpc(const char* method, json params = json::object(), bool withId = true)
    {
        json r = {{"jsonrpc", "2.0"}, {"method", method}, {"params", std::move(params)}};
        if (withId) r["id"] = nextId++;
        auto out = tools.handle(r);
        return out ? *out : json(nullptr);
    }

    // Returns the whole response of a tools/call.
    json call(const char* tool, json args = json::object())
    {
        return rpc("tools/call", {{"name", tool}, {"arguments", std::move(args)}});
    }

    int count() const { return (int)doc.title().elements.size() - 1; }
    int stackIndex() { return doc.undoStack()->index(); }
};

bool isError(const json& r) { return r.contains("result") && r["result"].value("isError", false); }

// Parses the first text item of a successful tool result.
json payload(const json& r)
{
    return json::parse(r["result"]["content"][0]["text"].get<std::string>());
}

json elementSpec(const char* type, const char* id, json extra = json::object())
{
    json j = {{"type", type}};
    if (id) j["id"] = id;
    j.update(extra);
    return j;
}

bool hasElement(Fixture& f, const std::string& id)
{
    for (size_t i = 1; i < f.doc.title().elements.size(); ++i)
        if (f.doc.title().elements[i]->GetId() == id) return true;
    return false;
}

void testProtocol()
{
    Fixture f;
    json r = f.rpc("initialize", {{"protocolVersion", "2025-03-26"}});
    check(r["result"]["protocolVersion"] == "2025-03-26", "initialize echoes 2025-03-26");
    r = f.rpc("initialize", {{"protocolVersion", "1999-01-01"}});
    check(r["result"]["protocolVersion"] == "2025-06-18", "unknown version falls back to 2025-06-18");
    r = f.rpc("initialize", {{"protocolVersion", "2025-06-18"}});
    check(r["result"]["protocolVersion"] == "2025-06-18", "initialize echoes 2025-06-18");
    check(r["result"]["serverInfo"]["version"] == "test", "serverInfo carries APP_VERSION");

    check(f.tools.handle({{"jsonrpc", "2.0"}, {"method", "notifications/initialized"}}) == std::nullopt,
          "notification gets nullopt");
    check(f.tools.handle({{"jsonrpc", "2.0"}, {"id", 5}, {"result", json::object()}}) == std::nullopt,
          "response object gets nullopt");

    r = f.rpc("no/such/method");
    check(r["error"]["code"] == -32601, "unknown method is -32601");
    r = f.call("no_such_tool");
    check(r["error"]["code"] == -32602, "unknown tool is -32602");

    auto bad = f.tools.handle({{"jsonrpc", "2.0"}, {"id", 42}});
    check(bad && (*bad)["error"]["code"] == -32600 && (*bad)["id"] == 42,
          "request without method echoes id in -32600");

    r = f.rpc("tools/list");
    check(r["result"]["tools"].size() == 9, "tools/list has 9 tools");
}

void testAddElements()
{
    Fixture f;
    json r = f.call("add_elements",
                    {{"elements", json::array({elementSpec("rectangle", "box"),
                                               elementSpec("text", nullptr, {{"parent", "box"}})})}});
    check(!isError(r) && r.contains("result"), "add rectangle + text child succeeds");
    check(f.count() == 2, "two elements added");
    check(f.doc.getElement("text_1").GetParent() == &f.doc.getElement("box"),
          "text child is parented to the rectangle");
    check(f.sel.selection().level == SelectionId::Level::Element, "last added element is selected");
    f.doc.undoStack()->undo();
    check(f.count() == 0, "one undo removes both");

    // Generated ids avoid explicit ids in the same call.
    Fixture g;
    r = g.call("add_elements", {{"elements", json::array({elementSpec("text", nullptr),
                                                          elementSpec("text", "text_1"),
                                                          elementSpec("text", nullptr)})}});
    check(!isError(r), "generated and explicit ids in one call succeed");
    json ids = payload(r)["ids"];
    check(ids.size() == 3 && ids[0] != ids[1] && ids[0] != ids[2] && ids[1] != ids[2],
          "generated ids do not collide with explicit ids");
    check(ids[1] == "text_1", "explicit id kept");

    // Duplicate id rejected, state unchanged.
    Fixture h;
    h.call("add_elements", {{"elements", json::array({elementSpec("rectangle", "a")})}});
    const int n = h.count();
    const int idx = h.stackIndex();
    r = h.call("add_elements", {{"elements", json::array({elementSpec("rectangle", "a")})}});
    check(isError(r), "duplicate id against document is rejected");
    r = h.call("add_elements",
               {{"elements", json::array({elementSpec("rectangle", "b"), elementSpec("text", "b")})}});
    check(isError(r), "duplicate id within a call is rejected");
    check(h.count() == n && h.stackIndex() == idx, "rejected calls leave count and undo index unchanged");
}

void testUpdateElement()
{
    Fixture f;
    f.call("add_elements", {{"elements", json::array({elementSpec("rectangle", "r",
                                                                  {{"x", 10}, {"y", 10}, {"opacity", 1.0}}),
                                                      elementSpec("rectangle", "X",
                                                                  {{"x", 100}, {"y", 100}})})}});
    json r = f.call("update_element",
                    {{"id", "r"}, {"patch", {{"fill", {1, 0, 0, 1}}, {"opacity", 0.5}}}});
    check(!isError(r), "fill/opacity patch succeeds");
    check(std::abs(f.doc.getElement("r").opacity - 0.5) < 1e-6, "opacity applied");
    check(payload(r)["fill"] == json::array({1, 0, 0, 1}), "fill applied and returned");
    f.doc.undoStack()->undo();
    check(std::abs(f.doc.getElement("r").opacity - 1.0) < 1e-6, "undo restores opacity");
    check(!TitleDocument::elementToJson(f.doc.getElement("r")).contains("fill"), "undo restores fill");

    // Reparent with x/y equal to the current local values.
    r = f.call("update_element", {{"id", "r"}, {"patch", {{"parent", "X"}, {"x", 10}, {"y", 10}}}});
    check(!isError(r), "reparent patch succeeds");
    VisualElement& el = f.doc.getElement("r");
    check(el.GetParent() == &f.doc.getElement("X"), "element is under X");
    check(el.GetBounds().x == 10 && el.GetBounds().y == 10, "local position is 10,10 under X");

    r = f.call("update_element", {{"id", "r"}, {"patch", {{"type", "text"}}}});
    check(isError(r), "type change is rejected");

    r = f.call("update_element", {{"id", "r"}, {"patch", {{"id", "renamed"}}}});
    check(!isError(r) && hasElement(f, "renamed") && !hasElement(f, "r"), "rename works");
    r = f.call("update_element", {{"id", "renamed"}, {"patch", {{"id", "X"}}}});
    check(isError(r), "rename to an existing id is rejected");
}

void testFitToChildren()
{
    Fixture f;
    f.call("add_elements",
           {{"elements",
             json::array({elementSpec("rectangle", "p",
                                      {{"x", 50}, {"y", 60}, {"w", 100}, {"h", 100},
                                       {"fit_to_children", true},
                                       {"children_padding", {5, 5, 5, 5}}}),
                          elementSpec("rectangle", "c",
                                      {{"parent", "p"}, {"x", 10}, {"y", 12}, {"w", 40}, {"h", 30}})})}});
    auto snap = [&] {
        const auto pb = f.doc.getElement("p").GetBounds();
        const auto cb = f.doc.getElement("c").GetBounds();
        return std::array<float, 8>{(float)pb.x, (float)pb.y, (float)pb.width, (float)pb.height,
                                    (float)cb.x, (float)cb.y, (float)cb.width, (float)cb.height};
    };
    const auto before = snap();
    json r = f.call("update_element", {{"id", "p"}, {"patch", {{"children_padding", {20, 20, 20, 20}}}}});
    check(!isError(r), "children_padding patch succeeds");
    check(snap() != before, "padding change alters the bounds");
    f.doc.undoStack()->undo();
    check(snap() == before, "undo restores parent and child bounds exactly");
    check(f.doc.getElement("c").GetParent() == &f.doc.getElement("p"), "child still under parent after undo");
}

void testDelete()
{
    Fixture f;
    f.call("add_elements", {{"elements", json::array({elementSpec("rectangle", "p"),
                                                      elementSpec("rectangle", "c", {{"parent", "p"}})})}});
    json r = f.call("delete_elements", {{"ids", {"p"}}});
    check(!isError(r), "delete parent succeeds");
    check(payload(r)["deleted"] == json::array({"c", "p"}), "deleted lists child then parent");
    check(f.count() == 0, "child is deleted with parent");
    f.doc.undoStack()->undo();
    check(f.count() == 2 && hasElement(f, "p") && hasElement(f, "c"), "undo restores both");
    check(f.doc.getElement("c").GetParent() == &f.doc.getElement("p"), "child's parent is the parent again");

    const int idx = f.stackIndex();
    r = f.call("delete_elements", {{"ids", {"p", "missing"}}});
    check(isError(r) && f.stackIndex() == idx && f.count() == 2, "unknown id rejects the whole call");
}

void testTemplate()
{
    Fixture f;
    for (const char* type : {"rectangle", "text", "image", "qr_code"}) {
        json r = f.call("get_element_template", {{"type", type}});
        check(!isError(r) && r.contains("result"), (std::string("template ") + type).c_str());
        json t = payload(r);
        check(t.contains("shadow") && t.contains("anim_in"),
              (std::string("template has shadow and anim_in: ") + type).c_str());
        t["id"] = std::string("tpl_") + type;
        const int before = f.count();
        json add = f.call("add_elements", {{"elements", json::array({t})}});
        check(!isError(add) && f.count() == before + 1,
              (std::string("template fed back into add_elements: ") + type).c_str());
    }
    check(isError(f.call("get_element_template", {{"type", "bogus"}})), "template rejects bad type");
}

void testBusy()
{
    Fixture f;
    bool busy = true;
    f.tools.setBusyCheck([&] { return busy; });
    const int idx = f.stackIndex();
    json r = f.call("add_elements", {{"elements", json::array({elementSpec("rectangle", "a")})}});
    check(isError(r), "add_elements is rejected while busy");
    check(r["result"]["content"][0]["text"].get<std::string>().find("busy") != std::string::npos,
          "busy error says the editor is busy");
    check(f.count() == 0 && f.stackIndex() == idx, "busy rejection leaves the document unchanged");
    check(isError(f.call("undo")), "undo is rejected while busy");
    check(!isError(f.call("get_title")), "get_title still works while busy");
    check(!isError(f.call("get_element_template", {{"type", "text"}})), "get_element_template works while busy");
    busy = false;
    check(!isError(f.call("add_elements", {{"elements", json::array({elementSpec("rectangle", "a")})}})),
          "add_elements works again when not busy");
}

void testRemoveSubtree()
{
    // RemoveElementCmd removes the whole subtree; undo restores order, links and local bounds.
    Fixture f;
    f.call("add_elements", {{"elements", json::array({
        elementSpec("rectangle", "a"),
        elementSpec("rectangle", "p", {{"x", 100}, {"y", 50}}),
        elementSpec("rectangle", "c", {{"parent", "p"}, {"x", 7}, {"y", 9}}),
        elementSpec("rectangle", "g", {{"parent", "c"}, {"x", 3}, {"y", 4}}),
        elementSpec("rectangle", "z")})}});
    auto ids = [&] {
        std::string out;
        for (size_t i = 1; i < f.doc.title().elements.size(); ++i)
            out += f.doc.title().elements[i]->GetId() + ",";
        return out;
    };
    const std::string before = ids();

    f.doc.undoStack()->push(new RemoveElementCmd(&f.doc, "p"));
    check(ids() == "a,z,", "removing a parent removes its descendants");
    f.doc.undoStack()->undo();
    check(ids() == before, "undo restores the original vector order");
    check(f.doc.getElement("g").GetParent() == &f.doc.getElement("c") &&
              f.doc.getElement("c").GetParent() == &f.doc.getElement("p"),
          "undo restores parent links");
    check(f.doc.getElement("c").GetBounds().x == 7 && f.doc.getElement("g").GetBounds().y == 4,
          "undo restores local bounds");

    // Parent and child both selected: the child's command finds nothing and does nothing.
    f.doc.undoStack()->beginMacro("Delete");
    f.doc.undoStack()->push(new RemoveElementCmd(&f.doc, "p"));
    f.doc.undoStack()->push(new RemoveElementCmd(&f.doc, "c"));
    f.doc.undoStack()->endMacro();
    check(ids() == "a,z,", "parent and child together delete once");
    f.doc.undoStack()->undo();
    check(ids() == before, "one undo restores both");
}

// A child stored before its parent in title.elements, with an unrelated element between them.
void testRemoveChildBeforeParent()
{
    auto build = [](Fixture& f) {
        f.call("add_elements", {{"elements", json::array({
            elementSpec("rectangle", "c", {{"x", 300}, {"y", 200}, {"w", 40}, {"h", 30}}),
            elementSpec("rectangle", "a"),
            elementSpec("rectangle", "p", {{"x", 100}, {"y", 50}})})}});
        f.call("update_element", {{"id", "c"}, {"patch", {{"parent", "p"}}}});   // vector order stays c,a,p
    };
    auto ids = [](Fixture& f) {
        std::string out;
        for (size_t i = 1; i < f.doc.title().elements.size(); ++i)
            out += f.doc.title().elements[i]->GetId() + ",";
        return out;
    };
    auto bounds = [](Fixture& f) {
        const auto b = f.doc.getElement("c").GetBounds();
        return std::array<double, 4>{b.x, b.y, b.width, b.height};
    };

    Fixture f;
    build(f);
    check(ids(f) == "c,a,p,", "setup: child is stored before its parent");
    check(f.doc.getElement("c").GetParent() == &f.doc.getElement("p"), "setup: child is under the parent");
    const auto cb = bounds(f);
    check(cb[0] == 200 && cb[1] == 150, "setup: child local bounds are relative to the parent");

    auto verify = [&](const char* when) {
        const std::string w = when;
        check(ids(f) == "c,a,p,", ("vector order is the original " + w).c_str());
        check(f.doc.getElement("c").GetParent() == &f.doc.getElement("p"), ("child parent link restored " + w).c_str());
        check(bounds(f) == cb, ("child local bounds unchanged " + w).c_str());
    };

    f.doc.undoStack()->push(new RemoveElementCmd(&f.doc, "p"));
    check(ids(f) == "a,", "removing the parent also removes the child stored before it");
    f.doc.undoStack()->undo();
    verify("after undo");
    f.doc.undoStack()->redo();
    check(ids(f) == "a,", "redo removes parent and child again");
    f.doc.undoStack()->undo();
    verify("after redo then undo");

    // (b) one macro: the child's command is built and pushed before the parent's.
    Fixture g;
    build(g);
    g.doc.undoStack()->beginMacro("Delete");
    g.doc.undoStack()->push(new RemoveElementCmd(&g.doc, "c"));
    g.doc.undoStack()->push(new RemoveElementCmd(&g.doc, "p"));
    g.doc.undoStack()->endMacro();
    check(ids(g) == "a,", "macro with child command first removes both");
    g.doc.undoStack()->undo();
    check(ids(g) == "c,a,p,", "macro undo restores the original vector order");
    check(g.doc.getElement("c").GetParent() == &g.doc.getElement("p"), "macro undo restores the parent link");
    const auto b2 = g.doc.getElement("c").GetBounds();
    check(b2.x == cb[0] && b2.y == cb[1] && b2.width == cb[2] && b2.height == cb[3],
          "macro undo restores the child's local bounds");
    g.doc.undoStack()->redo();
    g.doc.undoStack()->undo();
    check(ids(g) == "c,a,p," && g.doc.getElement("c").GetParent() == &g.doc.getElement("p"),
          "macro redo then undo restores order and link");
}

void testRender()
{
    Fixture f;
    f.call("set_title_properties", {{"width", 1920}, {"height", 1080}});
    f.call("add_elements", {{"elements", json::array({elementSpec("rectangle", "r", {{"fill", {1, 0, 0, 1}}})})}});
    json r = f.call("render_preview", {{"max_width", 100}});
    check(!isError(r), "render_preview succeeds");
    const json& c = r["result"]["content"];
    check(c[0]["type"] == "image" && c[0]["mimeType"] == "image/png", "first item is a PNG image");
    QByteArray bytes = QByteArray::fromBase64(QByteArray::fromStdString(c[0]["data"].get<std::string>()));
    check(bytes.startsWith(QByteArray("\x89PNG\r\n\x1a\n", 8)), "bytes start with the PNG signature");
    check(c[1]["text"].get<std::string>().find("Preview 100x56") == 0, "preview is scaled to 100x56");
}

} // namespace

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);

    testProtocol();
    testAddElements();
    testUpdateElement();
    testFitToChildren();
    testDelete();
    testTemplate();
    testRender();
    testBusy();
    testRemoveSubtree();
    testRemoveChildBeforeParent();

    std::printf("%d failure(s)\n", failures);
    return failures ? 1 : 0;
}
