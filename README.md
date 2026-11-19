# Eclipse
AstreaOS desktop components

Eclipse contains the native desktop shell and the Settings application. Its
components are organized around feature ownership and shared runtime
foundations:

- [Shell/Session](Shell/Session/) composes the resident session and owns IPC,
  context menus, and screenshot surface lifecycle. The shell also contains
  [Topbar](Shell/Topbar/), [Dock](Shell/Dock/), [Spotlight](Shell/Spotlight/),
  [AltTab](Shell/AltTab/), and
  [Paper](Shell/Paper/), which owns the wallpaper catalog and surface.
- `Apps/Settings/` provides the system settings UI and its Rust and Qt service
  integrations.
- `Downloads/` owns browser download integration and progress reporting.
- [SDK](SDK/) contains the installable Astrea SDK, public headers, and a consumer example.
- `shared/` provides cross-component application, platform, system, theme, and
  Typhon SDK foundations.

The [documentation index](docs/README.md) links to architecture, development
workflow, protocols, and historical material. The [tool index](tools/README.md)
lists repository-wide scripts by purpose. Settings and shared targets have
their own guides in [Settings](Apps/Settings/README.md) and [shared](shared/README.md).

Production `astrea-shell` builds require Qt 6.8+, LayerShellQt 6.4.5+ and its
`LayerShellQt::Interface` CMake target, plus Wayland client development files.
Non-standard installations are supplied with normal CMake package search
paths, for example `-DCMAKE_PREFIX_PATH=/path/to/layer-shell-qt-prefix` or
`-DLayerShellQt_DIR=/path/to/lib/cmake/LayerShellQt`. The explicit
`-DASTREA_ENABLE_LAYER_SHELL=OFF` mode is reserved for isolated development
and tests; Dock, AltTab, and Spotlight never fall back to ordinary Qt windows
at runtime.

Dock Stage 1 is always-visible when enabled, bottom-centered, and Layer Shell
work-area reserving. It displays configured pins and launches through
`astrea-launch`. Typhon provides compositor window and workspace protocols;
Dock intentionally does not simulate running, active, or minimized state.
