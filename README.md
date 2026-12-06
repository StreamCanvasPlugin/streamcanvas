# StreamCanvas

Live broadcast graphics for OBS Studio.

| Folder | What it is | Build |
|---|---|---|
| [`plugin/`](plugin) | OBS Studio plugin ("Graphics Source" + dock) | `cmake -S plugin -B build-plugin && cmake --build build-plugin` |
| [`editor/`](editor) | Standalone Qt6 title editor | `cmake -S editor -B build-editor && cmake --build build-editor` |
| [`engine/`](engine) | Rendering engine shared by both (not released on its own) | `cmake -S engine -B build-engine -DBUILD_TESTS=ON && cmake --build build-engine` |

`plugin/` and `editor/` are separate CMake projects. Each adds `../engine` with
`add_subdirectory`. They cannot share one build tree: the plugin builds the
engine with Lua scripting on, the editor with it off.

## Releases

| Product | Tag format | Workflow |
|---|---|---|
| Plugin | `1.2.3` | `.github/workflows/plugin-push.yaml` |
| Editor | `editor-1.2.3` | `.github/workflows/editor-push.yaml` |

The engine and editor were separate repositories until 2026-12. Their full
history is kept here under `engine/` and `editor/`.
