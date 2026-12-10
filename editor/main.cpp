#include "mainwindow.h"
#include "icons.h"
#include "mcp/McpTools.h"
#include "model/EditorTitle.h"
#include "model/TitleDocument.h"

#include <QApplication>
#include <QCoreApplication>
#include <QIcon>
#include <QPalette>

#include <cstring>
#include <iostream>
#include <string>

#include <nlohmann/json.hpp>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

// Headless MCP server: newline-delimited JSON-RPC on stdin/stdout, no window.
// Stdout carries protocol messages only; Qt logs go to stderr.
// ponytail: on Windows the exe uses the GUI subsystem. This relies on the parent
// passing redirected pipe handles, which the CRT then uses for std::cin/std::cout.
static int runMcpServer(int argc, char* argv[])
{
    using json = nlohmann::json;
#ifdef _WIN32
    // Keep "\n" as one byte so every message is exactly one line.
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);
#endif
    // Core only: no platform plugin is needed (fonts and drawing go through Pango/Cairo),
    // so a packaged build works without one. No event loop: each request is handled in turn.
    QCoreApplication app(argc, argv);

    TitleDocument doc;
    EditorTitle selection(&doc);
    McpTools tools(&doc, &selection);

    auto write = [](const json& msg) {
        std::cout << msg.dump(-1, ' ', false, json::error_handler_t::replace) << '\n' << std::flush;
    };

    std::string line;
    while (std::getline(std::cin, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.find_first_not_of(" \t") == std::string::npos) continue;

        const json request = json::parse(line, nullptr, false);
        if (request.is_discarded()) {
            write({{"jsonrpc", "2.0"}, {"id", nullptr},
                   {"error", {{"code", -32700}, {"message", "Parse error"}}}});
            continue;
        }
        try {
            if (auto response = tools.handle(request)) write(*response);
        } catch (const std::exception& e) {
            write({{"jsonrpc", "2.0"}, {"id", request.is_object() && request.contains("id")
                                                 ? request["id"] : json(nullptr)},
                   {"error", {{"code", -32603}, {"message", e.what()}}}});
        }
    }
    return 0;
}

int main(int argc, char* argv[])
{
    for (int i = 1; i < argc; ++i)
        if (std::strcmp(argv[i], "--mcp") == 0) return runMcpServer(argc, argv);

#if defined(QT_DEBUG) && defined(__linux__)
    qputenv("QT_LINUX_ACCESSIBILITY_ALWAYS_ON", "1");
#endif
    QApplication a(argc, argv);

    // Initialize SARibbon's embedded Qt resources (required for static linking).
    Q_INIT_RESOURCE(SARibbonResource);

    // ── Dark palette ──────────────────────────────────────────────────────────
    QApplication::setStyle("Fusion");

    const QColor bg     {0x19, 0x19, 0x19}; // base / input background
    const QColor panel  {0x2b, 0x2b, 0x2b}; // window / button surface
    const QColor hover  {0x3c, 0x3c, 0x3c}; // hover state
    const QColor text   {0xda, 0xda, 0xda}; // primary text
    const QColor dim    {0x68, 0x68, 0x68}; // disabled / placeholder
    const QColor accent {0x3d, 0x78, 0xb8}; // selection / highlight

    QPalette dark;
    dark.setColor(QPalette::Window,          panel);
    dark.setColor(QPalette::WindowText,      text);
    dark.setColor(QPalette::Base,            bg);
    dark.setColor(QPalette::AlternateBase,   QColor{0x22, 0x22, 0x22});
    dark.setColor(QPalette::ToolTipBase,     panel);
    dark.setColor(QPalette::ToolTipText,     text);
    dark.setColor(QPalette::PlaceholderText, dim);
    dark.setColor(QPalette::Text,            text);
    dark.setColor(QPalette::Button,          panel);
    dark.setColor(QPalette::ButtonText,      text);
    dark.setColor(QPalette::BrightText,      Qt::white);
    dark.setColor(QPalette::Link,            accent);
    dark.setColor(QPalette::Highlight,       accent);
    dark.setColor(QPalette::HighlightedText, Qt::white);
    dark.setColor(QPalette::Mid,             hover);
    dark.setColor(QPalette::Dark,            bg);
    dark.setColor(QPalette::Shadow,          QColor{0x0a, 0x0a, 0x0a});

    dark.setColor(QPalette::Disabled, QPalette::Text,            dim);
    dark.setColor(QPalette::Disabled, QPalette::ButtonText,      dim);
    dark.setColor(QPalette::Disabled, QPalette::WindowText,      dim);
    dark.setColor(QPalette::Disabled, QPalette::Highlight,       QColor{0x22, 0x44, 0x66});
    dark.setColor(QPalette::Disabled, QPalette::HighlightedText, dim);

    a.setPalette(dark);
    a.setStyleSheet(
        "QMainWindow::separator { width: 5px; height: 5px; background: #232323; }"
        "QMainWindow::separator:hover { background: #3c3c3c; }");
    // ─────────────────────────────────────────────────────────────────────────

    QApplication::setWindowIcon(QIcon(":/icons/app.png"));

    initIcons();
    MainWindow w;
    w.resize(1280, 720);
    w.show();
    return QApplication::exec();
}
