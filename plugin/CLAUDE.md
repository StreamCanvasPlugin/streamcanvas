# CLAUDE.md

OBS Studio plugin that exposes a "Graphics Source" which renders the process-global `Scene`'s `Title`s via Cairo and uploads the result as an OBS texture each frame.

## Build

Run from `plugin/` (the engine is at `../engine`, added with `add_subdirectory`):

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j$(nproc)
```

Requires OBS development headers and Qt6 installed system-wide.

To install into the current user's local OBS config for testing (instead of
system paths), use the `linux-dev` preset:

```bash
cmake --preset linux-dev
cmake --build --preset linux-dev
cmake --install build_linux_dev   # installs into ~/.config/obs-studio/plugins/stream-canvas
```

## Source files (`src/`)

- `plugin-main.cpp` — `obs_module_load` / `obs_module_unload`: registers the OBS source type, creates the dock widget, and installs the one global `obs_add_tick_callback` that drives `Scene::Tick`. (`src/plugin-main.c` also exists on disk but is **not** in `target_sources` — it's a dead leftover of an earlier C entry point and is not compiled.)
- `plugin-support.h` — OBS logging macros (`blog()`-based)
- `graphics-source.cpp` — OBS source implementation: allocates a Cairo surface, calls `g_scene.Render()` into it, uploads pixels to an OBS texture via `gs_texture_set_image()`. It does **not** tick — see "Key patterns"
- `shared-title.h/cpp` — `g_scene`, the process-global `Scene` owning every `Title` and the `DataPool`; `g_scene_mutex`, the single lock serializing all access to it; `TitleRow`, the dock's Qt-free per-row host metadata
- `app-config.h/cpp` — reads/writes plugin config (per-title entries, data-source pool entries) to a per-profile/scene-collection JSON file. Schema v7: a `DataSourceEntry` carries `kind` (`"file"` or `"manual"`); a manual entry has no `path` and instead stores `name`, `columns` (element id + `"text"`/`"image"`), and `rows` (kept ragged verbatim — a row may be shorter or longer than `columns`). A file entry may carry `properties`, a JSON object of script property values; a missing key means none are saved.
- `app-settings.h/cpp` — reads/writes app-level settings (currently: external editor path)
- `settings-dialog.h/cpp` — app-level dialog: editor path plus the "Data Sources" tab (add/edit/reload/remove pool entries; emits requests, does no I/O itself)
- `title-settings-dialog.h/cpp` — per-title dialog: a combo box pointing the title at one of the pool's source ids, the resulting record table/selection, the auto-hide duration, and the "New custom data source..." button and the edit button (list icon; emits requests; the dock does the actual pool mutation). The edit button edits a `ManualDataSource`'s table, or opens the properties of a `ScriptDataSource` that declares any
- `manual-source-dialog.h/cpp` — editor for one `ManualDataSource`'s table (name, columns chosen from the title's text and image elements, records), opened by the dock from the per-title dialog or the Data Sources tab; owns no pool/scene state, does no I/O beyond its own image-path file picker
- `script-properties-dialog.h/cpp` — form built from a `ScriptDataSource`'s declared properties. Holds the source id, not a pointer, and looks the source up each time
- `graphics-dock.h/cpp` — OBS dock widget (each title row has an In/Out button and a three-dots menu with Settings, Reload and Remove): owns `m_rows` and `g_scene`'s lifecycle (add/reload/remove titles and data sources, config load/save, profile/scene-collection switch)
- `ui-util.h/cpp` — Qt presentation helpers shared by the dock and both dialogs (`makeIconButton`, `displayNameForPath`); no pool access, no I/O
- `icons.h/cpp` — themed icon lookup for dock/dialog buttons

## Engine

The engine is at `../engine/` in this repository (not a submodule). Include engine headers as:

```cpp
#include "engine/scene.h"
#include "engine/title.h"
#include "engine/data-pool.h"
#include "engine/uuid.h"
// etc.
```

Do not add engine headers to `src/` — they live in `../engine/`.

## Key patterns

- **One global `Scene`, one global mutex.** `engine/scene.h` documents `Scene` and its `Title`s as single-threaded. The plugin has two threads that need them (the Qt UI thread and the OBS render thread), so `g_scene_mutex` is how they take turns being that thread. Every read or write of `g_scene`, or of any `Title*` it owns, happens under that lock.
- **The Scene is ticked once per frame, globally** — from the `obs_add_tick_callback` installed in `plugin-main.cpp`, not from `source_video_tick`. There may be several Graphics Source instances in a scene collection but only one `Scene`; ticking per instance would advance every animation N× per frame. Each source instance only *renders* (`g_scene.Render(cr, w, h)`) into its own Cairo surface.
- `graphics-source.cpp` owns the Cairo surface lifecycle. Surface is recreated if the OBS video canvas size changes.
- **Data is pulled, not pushed.** `DataPool` (`g_scene.Pool()`) owns every `IDataSource` and caches what it polls; it knows nothing about `Title`. A `Title` names the source it reads in `Title::dataSourceId` and pulls that cache itself in its own `Tick` (version-compared, so an unchanged source costs one integer compare). Binding is plain assignment — there is no `Bind`/`Unbind`.
- **Never call `Pool().DataBlocking()` while holding `g_scene_mutex`** — it can take seconds for a network-backed `ScriptDataSource`, and that would freeze OBS rendering. `graphics-dock.cpp`'s `onToggle` therefore fetches on a `QtConcurrent` worker with no lock held, then posts the **records** back to the UI thread and calls the three-argument `Title::TriggerIn(recordIndex, duration, records)`, which applies what it's given. Using the two-argument overload here would be the bug this replaced: that one calls `DataBlocking` itself — deliberately ignoring the cache — so the fetch would happen a second time, under the lock, and stall every frame for its duration. The pool's own registry/cache calls (`Add`/`Remove`/`Ids`/`Get`/`Data`/`Has`) are individually thread-safe and need no scene lock.
- `Title::onTriggerIn`/`onTriggerOut` subscribers fire **under `g_scene_mutex`, on the render thread**, from inside `Scene::Tick` (e.g. an auto-hide timeout or a script's `trigger_out`). They must stay non-blocking: `Qt::QueuedConnection` only, never `BlockingQueuedConnection`.
- **Identity is uuids, and the host persists them.** `Title::id` and `IDataSource::GetId()` are both uuids; `Title::name` is the human-readable name a Lua script searches with `scene.find_titles(name)`. `Scene::AddTitle` regenerates a *colliding* title id and persists nothing, so `app-config.cpp` (schema v7) stores both ids and the dock restores them — `Title::id` before `AddTitle`, and `IDataSource::SetId()` before `Pool().Add()`. That is what keeps a script's `trigger_out(title)` targeting the same title across a reload or a restart.
- `GraphicsDockWidget::clearTitles()` tears down `g_scene.Clear()` then `g_scene.Pool().Clear()` under one lock. `Scene` owns both halves now, so there is no ordering hazard between a `Title` dying and a source still referencing it.
- **A `ManualDataSource` has no file behind it** — `GetFilePath()` is always empty. `checkDataSourceHealth()` treats an empty path as healthy rather than checking existence (a file-existence check is meaningless with no file), and the Data Sources tab hides its Reload button for the same reason. Its editor (`manual-source-dialog.h`) is reached from the per-title dialog's "New custom data source..." and edit buttons and from the Data Sources tab's edit button (`GraphicsDockWidget::editDataSource`), never from the app-level "Add Data Source..." file picker. From the Data Sources tab there is no `TitleRow`, so element names come from the first title bound to the source, and after `exec()` the dock re-checks that the pool still holds the source. After Create/Edit, `graphics-dock.cpp` calls `Pool().DataBlocking(id)` with no scene lock held before refreshing the UI: for a `ManualDataSource` that's the inherited default (`GetData()`), so it returns instantly, but it still bumps the pool's cache version immediately — without it the just-saved edit would keep showing the pool's previous cache for up to one 0.25s poll interval.
- **Script properties dialogs.** The dock keeps at most one `ScriptPropertiesDialog` per source id (`m_scriptDialogs`). `valuesChanged` calls `saveConfig()`, which writes `ScriptDataSource::PropertyValues()` into the entry. A reload reads the values from the old source and passes them to the new one, then calls `rebuild()`. `closeScriptDialog()`/`closeScriptDialogs()` flush, disconnect and delete the dialog; call them before the pool changes (source removal, `clearTitles()`), so a late flush cannot write into the next context's config.

## Adding a new source file

Add both `.h` and `.cpp` to `target_sources` in `CMakeLists.txt`.
