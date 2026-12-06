# CLAUDE.md

Monorepo for StreamCanvas. Three parts, each with its own CLAUDE.md:

| Folder | Read |
|---|---|
| `plugin/` | `plugin/CLAUDE.md` — OBS plugin |
| `editor/` | `editor/CLAUDE.md` — Qt6 title editor |
| `engine/` | `engine/CLAUDE.md` — rendering engine used by both |

- `plugin/` and `editor/` are standalone CMake projects. Configure them with `-S plugin` / `-S editor`. Each adds `../engine` with `add_subdirectory`. There is no top-level CMakeLists.txt, because the plugin builds the engine with `ENABLE_LUA_SCRIPTING=ON` and the editor with it `OFF`.
- Engine headers are included as `#include "engine/x.h"` (the engine exports the repository root as its include directory).
- CI is GitHub Actions only, in `.github/workflows/` with `plugin-` and `editor-` prefixes and `paths:` filters. The engine is not a deliverable and has no workflow of its own; the plugin and editor builds compile it (both workflows also trigger on `engine/**`). The OBS template scripts the plugin workflows run live in `plugin/.github/scripts/`.
- Tags: plugin releases use bare versions (`1.2.3`); editor releases use `editor-1.2.3`.
