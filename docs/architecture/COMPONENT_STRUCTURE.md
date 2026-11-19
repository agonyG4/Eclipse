# Eclipse Component Structure

Eclipse components may use the directories that fit their responsibilities. This is a guideline for keeping ownership clear, not a required framework.

> A component does not need every directory.

Create a directory when the component has work that belongs there. Do not add empty directories for symmetry.

## Responsibilities

| Directory | Responsibility |
| --- | --- |
| `app/` | Optional standalone process entrypoint and top-level process composition. A component hosted by another process may not need it. |
| `core/` | Feature-owned models, controllers, state machines, pure policies, and platform-independent calculations. Core must not depend outward on platform implementations. |
| `services/` | Long-lived feature services and watchers that are not tied to one platform backend. Services may depend on core and shared foundations. Keep arbitrary helper classes out of this directory. |
| `platform/<backend>/` | Adapters for operating systems, compositors, protocols, IPC transports, native APIs, Rust bridges, Wayland, Hyprland, Typhon, and similar environments. Adapters may depend inward on core and services; core must not depend back on them. |
| `qml/` | Presentation and reusable declarative UI components. QML consumes the feature-facing QObject and model surface supplied by the appropriate runtime or composition layer. |
| `tests/` | Tests arranged around production ownership boundaries. Core tests should not require a platform target unless they are explicitly integration tests. |
| `cmake/` | Optional component-specific CMake helpers. |
| `assets/` | Optional component-owned images, fonts, and other assets. |
| `docs/` | Optional component documentation. |
| `packaging/` | Optional installation and distribution files. |
| `backend/` | Optional backend implementation, such as a Rust crate or another separately organized runtime. |

The preferred dependency direction is:

```text
core and shared foundations
            ↑
         services
            ↑
   platform adapters
            ↑
app / Shell composition root
```

Each layer may depend on the layer below it. The composition root wires feature components and platform adapters together. QML receives the feature-facing objects through that runtime composition.

Filesystem layers and CMake targets are related, but they do not need to map one-to-one. For example, a small `services/` directory may reasonably compile into the component's core library instead of creating a one-file library.

Sibling product components should not reach into one another's concrete controllers just because their folders are nearby. Compose cross-component behavior in the owning composition root or define a deliberately shared contract when one is needed. Avoid global service locators and global event buses.

## Shell session

`Shell/Session/` contains the resident shell executable and the code that wires
Dock, Topbar, AltTab, Spotlight, and Paper together. It also owns the context
menu, screenshot and window preview integration, and session-specific tests,
packaging, and tools. The feature directories sit directly under `Shell/`.

## Bar: first cleaned-up example

Bar is the first component organized around these boundaries:

```text
Shell/Topbar/
├── core/                 # controllers, models, layout metrics and pure layout policy
├── services/             # BarClockService
├── platform/wayland/     # Layer Shell policy, surfaces, bundles and lifecycle manager
├── qml/                  # root surfaces and reusable components
└── tests/                # core, Wayland, QML and architecture checks
```

`astrea-bar-core` owns Bar core and service sources. `astrea-bar-wayland` owns the Wayland adapter and depends on `astrea-bar-core`. This is an example of the intended dependency direction, not a claim that other Eclipse components already follow the same structure.

## Dock: second cleaned-up example

Dock now follows the same internal dependency direction:

```text
Shell/Dock/
├── core/                 # models, controller, runtime contract and pin-store port
├── services/             # config watcher and file-backed pin persistence
├── platform/runtime/     # environment and runtime path resolution
├── platform/typhon/      # compositor adapter
├── platform/wayland/     # surface and input integration
├── qml/
└── tests/
```

`DockController` depends on the core-owned `DockPinStore` capability.
`DockConfigPersistence` implements it, while Shell owns and injects the
file-backed service. `astrea-dock-runtime` intentionally aggregates Dock core,
services and platform/runtime sources; internal source layers do not require
one CMake target per directory. The Typhon and Wayland adapters remain in
their existing resident targets.

## Scope

Use the structure to make existing ownership and dependency direction visible. It does not require splitting large files, creating a library for every directory, or adding abstractions without a real boundary to protect.


## Current ownership notes

AltTab keeps its shortcut policy and compositor contract in `Shell/AltTab/core/`.
The Typhon shortcut phase translation lives in `Shell/AltTab/platform/typhon/`, and
the old compositor include path forwards to the core contract for compatibility.
`AltTabController` depends on the core contract; concrete compositor adapters
remain platform owned.

`Apps/Settings/qml/pages/system/DisplayLogic.js` contains pure display naming,
bounds, mode grouping and selection, and formatting calculations. It receives
output or mode values as arguments; display UI state, route selection,
controller mutations, and refresh timers remain in `Display.qml`.

Shell keeps screenshot slot ownership and teardown in
`AstreaShellApplication`; `ScreenshotSurfaces.cpp` holds the existing surface
composition methods without changing their receiver, callbacks, or destruction
order. `SettingsController` remains a broad integration point and is not
split as part of this cleanup.
