#pragma once

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include <QObject>
#include <nlohmann/json.hpp>

class TitleDocument;
class EditorTitle;

// MCP (Model Context Protocol) JSON-RPC 2.0 dispatcher and tool implementations.
// No transport: the caller passes each request object to handle() and sends back
// the returned response. Call it from one thread only, because the tools mutate
// the TitleDocument through its undo stack.
class McpTools : public QObject {
    Q_OBJECT
public:
    McpTools(TitleDocument* doc, EditorTitle* editorTitle, QObject* parent = nullptr);

    // Returns the response object, or nullopt for a notification (no "id").
    std::optional<nlohmann::json> handle(const nlohmann::json& request);

private:
    struct Tool {
        std::string name;
        std::string description;
        nlohmann::json inputSchema;
        // Returns the MCP content array. Throws std::exception on failure.
        std::function<nlohmann::json(const nlohmann::json& args)> run;
    };

    void registerTools();

    // Tools
    nlohmann::json toolGetTitle(const nlohmann::json& args);
    nlohmann::json toolGetElementTemplate(const nlohmann::json& args);
    nlohmann::json toolSetTitleProperties(const nlohmann::json& args);
    nlohmann::json toolAddElements(const nlohmann::json& args);
    nlohmann::json toolUpdateElement(const nlohmann::json& args);
    nlohmann::json toolDeleteElements(const nlohmann::json& args);
    nlohmann::json toolUndo(const nlohmann::json& args);
    nlohmann::json toolRedo(const nlohmann::json& args);
    nlohmann::json toolRenderPreview(const nlohmann::json& args);
    nlohmann::json toolNewTitle(const nlohmann::json& args);
    nlohmann::json toolOpenTitle(const nlohmann::json& args);
    nlohmann::json toolSaveTitle(const nlohmann::json& args);

    // Helpers
    nlohmann::json titleSummary(bool withElements) const;
    nlohmann::json undoState() const;
    int elementIndex(const std::string& id) const;   // -1 if absent
    nlohmann::json elementJson(const std::string& id) const;
    // Runs fn between beginMacro/endMacro. On an exception, ends the macro and
    // undoes whatever it pushed, then rethrows.
    void runMacro(const QString& name, const std::function<void()>& fn);

    TitleDocument* m_doc;
    EditorTitle* m_editorTitle;
    std::vector<Tool> m_tools;
};
