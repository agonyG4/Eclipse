# Astrea Shared Targets

The root [CMakeLists.txt](CMakeLists.txt) loads build definitions next to the
code they own, such as [system services](system/Targets.cmake),
[StatusNotifier](statusnotifier/Targets.cmake), [Wayland](platform/wayland/),
and [Typhon](platform/typhon/). The cross-component Qt/QML foundation lives in
[cmake/Core.cmake](cmake/Core.cmake).

The shared foundation is split by runtime ownership:

- `astrea-shared-core` contains compositor-independent icons, desktop-entry
  catalogue, launcher helpers, and the `Astrea.Shared` QML module;
- `astrea-shared-layer-shell` contains `LayerShellHelper` and owns the
  LayerShellQt/Wayland links, the compositor protocol probe, and the
  compile-time capability flag.

Settings links only the core target and its QML plugin. Dock, Spotlight, and
AltTab link the layer-shell target because they configure Layer Shell surfaces.
The core target has no LayerShellQt headers, types, or transitive link
dependency. Production unified-shell builds require LayerShellQt; the
dependency-free helper stub is available only when the explicit
`ASTREA_ENABLE_LAYER_SHELL=OFF` development/test mode is selected.

`astrea-shared-system` is a separate native-service target. Audio and Network
use their existing C++ adapters. The reusable `shared/backend` Rust crate owns
BlueZ D-Bus communication, Bluetooth object tracking, operations, deadlines,
generation handling, and state policy, including pairing and device trust.
The Settings Bluetooth page consumes this shared contract through its own
controller; see the [Settings guide](../Apps/Settings/README.md). Shell and Bar use
the Qt compatibility facade for their existing Bluetooth popup.

`BluetoothService` remains a thin Qt compatibility facade, and
`BluetoothDeviceModel` remains C++ so the current Shell and Bar contract stays
stable. The core target remains free of PipeWire and D-Bus dependencies.
ShellRuntime owns service instances, and the shell application exposes them
to QML. QML handles presentation and input forwarding.

File search and session actions serve every shell surface (Start menu,
Spotlight, Topbar) instead of one of them. `FileQuery` (`system/files`, QML
type `Astrea.System.FileQuery`) is a live query against the
[file index daemon](../Index/README.md) (names, contents, `kind:`/`date:`
filters); when the daemon is unreachable it falls back to `FileIndexService`
(QML singleton `Astrea.System.FileIndex`), an in-process name index of the
XDG user folders. `SessionActions` (`system/session`, QML singleton
`Astrea.System.SessionActions`) locks, sleeps, restarts, shuts down and logs
out. Their logic is Rust (`shared/backend/src/file_index.rs`,
`session_actions.rs`); the Qt classes are thin facades reached through
`instance()`.

See the [component structure guide](../docs/architecture/COMPONENT_STRUCTURE.md) for how
these targets fit into Shell and Settings, and the [SDK architecture](../SDK/docs/SDK_ARCHITECTURE_V1.md)
for shared extension contracts.
