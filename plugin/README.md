# StreamCanvas

OBS Studio plugin that renders animated broadcast graphics overlays as a source. Scenes are authored in the [StreamCanvas Editor](../editor) and loaded at runtime.

## Dependencies

- OBS Studio (headers + `obs-frontend-api`)
- Qt6 (Widgets, Core)
- Cairo + Pango (via `../engine`)
- Lua 5.x (via `../engine`)
- CMake 3.28+

## Building

Run from `plugin/`:

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
```

Requires OBS development headers installed system-wide (or pointed to via `libobs_DIR`).

## Structure

```
src/                    OBS plugin sources
  plugin-main.c/cpp     Module entry point + dock registration
  graphics-source.cpp   OBS source implementation (Cairo → OBS texture)
  shared-scene.h/cpp    Global scene mutex + shared Scene instance
  graphics-dock.h/cpp   OBS dock widget (scene/data-source management)
  app-config.h/cpp      Plugin configuration (scene path, data sources)
  plugin-support.h      OBS logging helpers
cmake/                  OBS cmake build infrastructure
```

## Related folders

- [`../engine`](../engine) — rendering engine
- [`../editor`](../editor) — standalone scene editor

## AI disclosure

Parts of this project were built with the help of AI coding tools. All AI-assisted changes were reviewed before merging.
