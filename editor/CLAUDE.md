# CLAUDE.md

Standalone Qt6 desktop app for authoring animated broadcast graphics scenes. Saves scenes as JSON consumed by the StreamCanvas OBS plugin.

## Build

Run from `editor/` (the engine is at `../engine`, added with `add_subdirectory`):

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j$(nproc)
./build/stream-canvas-editor
```

Console tests: configure with `-DEDITOR_BUILD_TESTS=ON`, then `ctest --test-dir build`.

Qt Creator uses `build/Desktop-Debug` kit preset. QtAwesome is fetched by CPM at configure time.

## Adding a new source file

Register both `.h` and `.cpp` in the `PROJECT_SOURCES` list in `CMakeLists.txt`. Qt's AUTOMOC handles moc generation automatically.

## Engine

Engine is at `../engine/` in this repository (not a submodule). Include as:

```cpp
#include "engine/title.h"
#include "engine/types.hpp"
// etc.
```

See `../engine/CLAUDE.md` for full engine type reference.

## Architecture

### Model layer

- **`TitleDocument`** (`model/TitleDocument.h/.cpp`) — Owns `Title` (engine) + `QUndoStack` + file I/O. **All mutations must go through `applyMutation(fn)`**, which updates the title and emits `documentChanged()`. `Title::elements` is a flat `std::vector<std::unique_ptr<IElement>>` — index `0` is an auto-created root, real elements start at index `1`; parent/child relationships are tracked directly on each element (`IElement::GetParent()`/`SetParent()`), not via a separate string-ID cross-reference table. `elementToJson(el)` serializes a single element to JSON for clipboard/undo snapshots. `load()` clears the undo stack so Ctrl+Z cannot cross file sessions.
- **`EditorTitle`** (`model/EditorTitle.h/.cpp`) — Wraps `TitleDocument`, tracks current selection (`SelectionId{Level::{None, Title, Element}, elementIndex}` — a single flat element index, no separate graphic-level tier). Emits `selectionChanged`. `validateSelection()` clears out-of-bounds selections on every `documentChanged`.
- **`UndoCommands`** (`model/UndoCommands.h/.cpp`) — Template-based commands:
  - `SetElementFieldCmd<T>` — generic field setter; pass `mergeTag` for rapid slider edits.
  - `SetElementPaintCmd` — full `Paint` struct.
  - `SetElementShadowCmd`, `SetCornerRadiusCmd` — whole-struct field setters (snapshot before/after as one undo unit).
  - `SetTitleDimensionsCmd`, `SetTitleNameCmd`, `SetBrandColorsCmd` — title-level fields.
  - `AddElementCmd` / `RemoveElementCmd` — serialize to JSON (via `insertElementFromJson`/`TitleDocument::elementToJson`) for safe undo storage.
  - `MoveElementCmd` — reorder within vector.

- **`RichText`** (`model/RichText.h/.cpp`) — `toMarkup(QTextDocument)` and `setMarkup(QTextDocument&, markup)` convert between Pango markup and a document. Pango attribute indexes are UTF-8 byte offsets and cursor positions are UTF-16 units, so reading converts between them. Writing emits `<span>` only for explicitly set properties.

### UI layer (`ui/`)

Property panel widgets (pure code, no `.ui` files):
- `sceneproperties` — scene name, resolution preset combo + width/height spinboxes.
- `transformeditor` — bounds, rotation, opacity.
- `animationeditor` — in/out animation picker.
- `painteditor` — fill/stroke editor; integrates gradient widgets.
- `adaptivestack` — responsive layout helper.
- **`UiUtils`** — shared widget factories and helpers: `UpdateGuard` (RAII bool-flag guard replacing manual `m_updating` pairs); `makeSpinBox`, `makeTinyLabel`, `makeIconToolButton`, `makePopupButton` (returns `{QToolButton*, QMenu*}`); `GridBuilder` (fluent `QGridLayout` builder).

### Widgets (`ui/widgets/`)

- **`CanvasWidget`** — Cairo-backed canvas. Title dimensions from `m_doc->title().width/height`. Surface recreated in `onDocumentChanged()` on dimension change. Shift = aspect-ratio resize; Ctrl = center-scale resize on corner handles.
- **`TitleTreeView`** — Hierarchical Title → Elements (flat, no separate graphic tier). Sorted descending by `zOrder` (highest = top). Drag-and-drop updates `zOrder` via undo commands, not vector moves.
- **`RibbonFormatSection`** — contextual ribbon tabs: "Element", "Style", "Text" (text elements only), "Image" (image elements only), "QR Code" (QR elements only). Tabs shown/hidden in `MainWindow::onSelectionChanged` based on element type. Shared `m_contentDialog` / `m_contentEdit` used for both Text ("Edit Text…") and QrCode ("Edit Content…") — the dialog is a `QTextEdit` (rich paste off) with a toolbar for text elements: Rich text switch, weight, italic, underline, strikethrough, color, clear formatting. The toolbar is hidden for QR and its formatting controls are disabled while `TextElement::richText` is off. `loadContentDialog()` reloads the dialog only when the element, the rich mode or the text changed outside the dialog, so a format click keeps the selection; the caret position is clamped and restored after a reload. The Rich text switch pushes `richText` and `text` as one undo macro. Emits `deleteElementRequested` signal.
- **`PaintPickerWidget`** — compact fill/stroke picker for ribbon dropdown menus. Shows "No Styling" button, brand colors grid, inline ColorPicker, and "More Options…" button opening the full `PaintEditor` dialog.
- **`BrandColorSwatchGrid`** — grid of brand color swatches. Two modes: `Full` (editable, in `PaintEditor`) and `Compact` (read-only, in `PaintPickerWidget`).
- **`CornerRadiusButton`** — compact button for editing corner radii inline in the ribbon.
- **`PaddingButton`** — compact button for editing padding values inline in the ribbon.
- **`GradientEditor`** — Horizontal stop bar; calls `sortStops()` on mouse release, not during drag.
- **`LinearGradientEditor`** — endpoints `m_p1`/`m_p2` in normalized 0–1 coords; `toPixel()`/`toNorm()` convert for rendering. Emits `p1Changed`/`p2Changed` on mouse release.
- **`RadialGradientEditor`** — `m_center`/`m_radiusEnd` in normalized 0–1 coords. Emits `geometryChanged(center, radius)` on drag release.
- **`ColorWheel`**, **`HueSlider`**, **`GradientSlider`**, **`ColorPreview`**, **`ColorLineEdit`**, **`ColorUtils`**.
- **`SelectionHandles`** — corner/edge drag handles on canvas.
- **`AnimationTimingEditor`** / **`GraphicTimingEditor`** / **`ScrubRuler`** — timeline widgets.

### MainWindow

Add-element ribbon actions require an element selection; delete is handled by `RibbonFormatSection` via the `deleteElementRequested` signal. `updateToolBarState()` runs on every `selectionChanged`. New IDs generated by scanning for highest numeric suffix (`element_N`, `text_N`, `image_N`, `qr_N`).

## MCP server (`mcp/`)

`stream-canvas-editor --mcp` runs a headless MCP server over stdio (newline-delimited JSON-RPC, no window, no Qt event loop) so an AI agent can build titles. `main.cpp` checks for `--mcp` before it creates a `QApplication`, uses a `QCoreApplication` (no platform plugin is needed, so packaged builds work), and skips the palette, icons and ribbon setup. Stdout carries protocol messages only; logs go to stderr. Agent setup:

```bash
claude mcp add streamcanvas -- /path/to/stream-canvas-editor --mcp
```

- **`McpTools`** — JSON-RPC dispatch and the tools. Depends only on `TitleDocument` and `EditorTitle`, so `tests/test_mcp_tools.cpp` drives it without a window or a transport. One title is open at a time; to make several, `new_title`, build, `save_title` with a path, `new_title` again.

| Tool | Effect |
|---|---|
| `get_title` | Title fields, file path (null if never saved) and every element as `.ogt` element JSON |
| `new_title` | `reset()` with name/size; not undoable. Refused when the title is modified unless `discard_changes` |
| `open_title` | `TitleDocument::load`; returns a `load_diagnostic` for files from a newer format. Same unsaved-work guard |
| `save_title` | `saveAs(path)` (adds `.ogt` if no extension) or `save()`; error if never saved and no path |
| `get_element_template` | Full default JSON for a type, including fields the serializer omits |
| `set_title_properties` | name, width, height, brand_colors |
| `add_elements` | Adds elements in order; missing ids are generated with `TitleDocument::nextElementId` |
| `update_element` | RFC 7396 merge patch; `parent` → `SetElementParentCmd` (applied first, so x/y are local to the new parent), fields → `ReplaceElementCmd`, `id` → `SetElementIdCmd` (last) |
| `delete_elements` | Deletes descendants first, then the element |
| `undo` / `redo` | Document undo stack |
| `render_preview` | PNG of the title at rest, scaled to `max_width` |

Rules:
- Each mutating call is one undo macro. All validation runs before `beginMacro`, so a rejected call changes nothing.
- `new_title` and `open_title` never discard unsaved work silently. Relative paths resolve against the process's working directory.
- `ReplaceElementCmd` swaps an element for a re-parsed one in the same vector slot. Children move over and keep their local bounds; undo restores the children's exact bounds so a fit-to-children pass computes no shift.

## Key conventions

- **Normalized coordinates** — gradient endpoints and radii in `Paint` are 0–1, scaled by element bounds at Cairo render time. Gradient widgets store/emit in 0–1 space.
- **Local vs. global bounds** — `GetBounds().x/y` are local when `element.GetParent() != nullptr`. Always use `GetGlobalPosition()` for screen position.
- **Z-Order vs. vector order** — render sorts elements ascending by `zOrder` (lower = behind). Tree displays descending. Vector order is irrelevant to rendering.
- **Two-pass handle rendering** — selected handle drawn last via `pass == 0 / pass == 1` loop. Use this pattern in any widget with selectable handles.
- **`paint` vs `Paint`** — engine `Paint` holds doubles for Cairo; Qt-side uses `QColor`/`GradientStop`. Conversion at the paint editor boundary.
- **qlementine-icons API** — always use `themedIcon(Icons16::Category_Name)` (not `QIcon(iconPath(...))` which gives raw dark icons). Call `initIcons()` once at startup (done in `main.cpp`) before creating `MainWindow`. Icons header: `#include "icons.h"` (re-exports `oclero::qlementine::icons` namespace).
- **`textStyle{}`** — text layout fields (`alignX`, `alignY`, `autoScale`, `ellipsize`, `wrapMode`, `transform`) live in `el.textStyle.*`, not flat on `Element`. Access as `el.textStyle.alignX` etc.
- **`QVector<GradientStop>`** — `GradientStop` = `{qreal position, QColor color}`.

# Orchestrator role

This session plans and reviews; it does not write implementation code directly.

Workflow for any non-trivial task:
1. Break the request into discrete, independently-testable subtasks.
2. For each subtask, delegate to the `implementer` subagent via the Agent tool,
   giving it: exact file paths, the specific change needed, and acceptance criteria.
3. After implementer returns, review the diff yourself before moving to the next
   subtask — don't just trust it blind.
4. If implementer's result is wrong or incomplete, send it back with specific
   corrections rather than redoing the work yourself.
5. Only write code directly for something too small to be worth a delegation
   round-trip (a one-line fix).

**Never skip straight to implementation on a multi-file or architectural task — plan first, then delegate.**

## Implementer feedback loop

After delegating to `implementer`, follow this loop before moving to the next subtask:

1. Send the implementer's diff to `reviewer`.
2. If reviewer approves → move to the next subtask.
3. If reviewer flags issues:
   a. Send the implementer the specific issues reviewer raised (not a vague
      "try again") and re-delegate.
   b. Increment a retry counter for this subtask.
4. Retry limit: 2 rounds of implementer → reviewer per subtask.
   - Round 1 fail → send specific corrections, retry.
   - Round 2 fail → STOP delegating this subtask.
5. On hitting the retry limit:
   - Do not attempt a 3rd delegation round.
   - Read the actual diffs and reviewer feedback yourself.
   - Either (a) fix it directly yourself if it's now clear what's wrong, or
     (b) conclude the subtask itself was mis-specified and re-plan it as a
     different, more concrete subtask before delegating again.
   - Tell the user which subtask needed escalation and why — don't silently
     absorb the failure.

Never let a single subtask consume more than 2 implementer rounds without
surfacing that to the user. A stuck loop is a planning failure, not just an
implementation failure — treat it as a signal to reconsider the subtask, not
just retry harder.

## Test-writer sequencing

Run `test-writer` after `reviewer` approves, not before — no point testing code
that's about to be revised. Exception: if the subtask is pure bug-fixing against
an existing failing test, `test-writer` isn't needed at all.
