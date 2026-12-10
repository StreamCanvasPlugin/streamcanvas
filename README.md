# StreamCanvas

Live broadcast graphics for OBS Studio.

| Folder | What it is | Build |
|---|---|---|
| [`plugin/`](plugin) | OBS Studio plugin ("Graphics Source" + dock) | `cmake -S plugin -B build-plugin && cmake --build build-plugin` |
| [`editor/`](editor) | Standalone Qt6 title editor; `--mcp` runs it as an MCP server for AI agents | `cmake -S editor -B build-editor && cmake --build build-editor` |
| [`engine/`](engine) | Rendering engine shared by both (not released on its own) | `cmake -S engine -B build-engine -DBUILD_TESTS=ON && cmake --build build-engine` |

`plugin/` and `editor/` are separate CMake projects. Each adds `../engine` with
`add_subdirectory`. They cannot share one build tree: the plugin builds the
engine with Lua scripting on, the editor with it off.

## Releases

The plugin and the editor share one version and one release. Push a `1.2.3` tag:

```bash
git tag 1.2.3 && git push origin 1.2.3
```

`.github/workflows/release.yaml` builds both and creates one draft release.
Review the draft on GitHub and publish it.

| Package | Plugin | Editor |
|---|---|---|
| Windows | `stream-canvas-1.2.3-windows-x64.zip` | `stream-canvas-editor-1.2.3-windows-x64.zip` |
| macOS | `stream-canvas-1.2.3-macos-arm64.pkg` | `stream-canvas-editor-1.2.3-macos.dmg` |
| Linux | `stream-canvas-1.2.3-x86_64-linux-gnu.deb` | `stream-canvas-editor-1.2.3-linux-x86_64.AppImage` |

Until 1.1.35 (plugin) and 1.3.2 (editor) they were released separately, and
editor tags had an `editor-` prefix.

The engine and editor were separate repositories until 2026-12. Their full
history is kept here under `engine/` and `editor/`.
