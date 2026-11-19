# Astrea Shared Targets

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

See the [component structure guide](../docs/architecture/COMPONENT_STRUCTURE.md) for how
these targets fit into Shell and Settings, and the [SDK architecture](../SDK/docs/SDK_ARCHITECTURE_V1.md)
for shared extension contracts.
