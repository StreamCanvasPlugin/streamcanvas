# StreamCanvas Editor

Standalone Qt6 desktop application for authoring animated broadcast graphics scenes. Scenes are saved as JSON and loaded by the [StreamCanvas](../plugin) OBS plugin at runtime.

## Dependencies

- Qt6 (Widgets, Svg)
- Cairo + Pango (via `../engine`)
- CMake 3.16+

SARibbon, qlementine-icons and nlohmann/json are fetched by CPM at configure time.

## Building

Run from `editor/`:

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
./build/stream-canvas-editor
```

Console tests: configure with `-DEDITOR_BUILD_TESTS=ON`, then run `ctest --test-dir build`.

## AI agents (MCP)

`stream-canvas-editor --mcp` runs the editor as a headless [MCP](https://modelcontextprotocol.io) server over stdin and stdout. An AI agent uses it to create, edit, preview and save `.ogt` titles. No window opens.

```bash
claude mcp add streamcanvas -- /path/to/stream-canvas-editor --mcp
```

The agent works on one title at a time: `new_title`, build it, `save_title` with a path, then `new_title` again. See `CLAUDE.md` for the tool list and rules.

## Structure

```
main.cpp              GUI startup, and the --mcp stdio loop
mainwindow.h/cpp      Ribbon, menus, clipboard, file actions
model/
  TitleDocument.*     Title ownership, undo stack, file I/O
  EditorTitle.*       Selection tracking
  UndoCommands.*      Undo commands
  RichText.*          Pango markup <-> QTextDocument
mcp/
  McpTools.*          MCP JSON-RPC dispatch and tools
ui/                   Property editors and shared widget helpers
ui/widgets/           Canvas, tree, timeline, color and gradient widgets
tests/                Console tests (test_rich_text_document, test_mcp_tools)
templates/            Title templates
packaging/            Desktop entry and store copy
```

## Related folders

- [`../engine`](../engine) — rendering engine
- [`../plugin`](../plugin) — OBS plugin that loads scenes produced by this editor

## AI disclosure

Parts of this project were built with the help of AI coding tools. All AI-assisted changes were reviewed before merging.
