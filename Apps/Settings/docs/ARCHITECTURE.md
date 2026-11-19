# Astrea Settings Architecture

`astrea-settings` is a native Qt 6 application and a normal frameless Wayland
toplevel. QML / Qt Quick owns presentation and interaction. CXX-Qt is a thin
generated Qt boundary for migrated backends. Rust owns migrated backend,
domain, and system logic such as Animations/Typhon, Appearance preferences, and
installed icon themes. C++ owns application composition and remaining
unmigrated Qt/system services.

## Composition Root

`SettingsApplication` is the only composition root:

```text
AdminGroupDetector
  -> SettingsUserProfileProvider
      -> SettingsUserProfile
SettingsNavigationCatalog
  -> SettingsNavigationModel
SettingsIconResolver
  -> SettingsController
      -> Astrea::System::BluetoothService
          -> shared Rust Bluetooth engine -> BlueZ/system D-Bus
      -> Astrea::System::AudioService
          -> shared PipeWireAudioBackend -> PipeWire
      -> Astrea::System::NetworkService
          -> NetworkManagerBackend -> NetworkManagerState -> system D-Bus
ThemeController
SettingsTranslationController
SettingsDockController -> shared DockConfigStore
SettingsController.animations
  -> CXX-Qt SettingsAnimationController QObject
      -> Rust animation state and typed Typhon client
SettingsController.appearance
  -> CXX-Qt SettingsAppearanceController QObject
      -> Rust Appearance mutation boundary
          -> ThemeConfigStore -> theme.json
SettingsController.icons
  -> CXX-Qt SettingsIconsController QObject
      -> Rust Icons domain
          -> ThemeConfigStore -> theme.json
VisualEffects.qml
  -> SettingsController.visualEffects
      -> CXX-Qt SettingsVisualEffectsController QObject
          -> Rust Phase 2A MaterialConfiguration state
          -> Rust Phase 2B Material Program state
              -> one bounded typed Typhon control client
                  -> astrea.control v1 -> Typhon-owned material configuration and programs
theme.json
  -> ThemeController watcher and legacy Shell/Dock/Bar projections
QQmlApplicationEngine
```

The application registers the stable context properties `SettingsController`,
`ThemeController`, and `I18n`, plus the existing `astrea-icon` image provider.
The provider is owned by the QML engine and is not duplicated as a context
property. It also owns metadata, QML startup, fatal warning reporting, and
exactly-one-root validation.

`SettingsApplication` starts `SettingsController.bluetooth`,
`SettingsController.audio`, and `SettingsController.network` after constructing
the controller and before loading QML. It registers the shared
`Astrea::System` enum namespace before creating the QML engine. Audio,
Bluetooth, and NetworkManager startup failures remain service state and do not
prevent Settings from opening. Internet pages consume the controller-owned
`NetworkService`; page creation and navigation do not start another service.
The engine is destroyed before the controller, so page teardown can release its
discovery lease and cancel an active pairing before the shared services are
stopped by their destructors.

The Audio page's Spatial Audio toggle uses the independent
`SettingsController.spatialAudio` controller and the shared
`SpatialAudioConfigStore` to mutate the same `AstreaOS/audio/spatial.json`
desired-state file watched by Shell. Settings owns that persisted user intent;
Shell owns runtime preparation and teardown. The toggle does not report runtime
health, and enabling it does not select Astrea as the default output. QML does
not access the config file, HRTF assets, or DSP.

## Target Boundaries

`astrea-settings-core` is a reusable static native library. Its public link
interface is `Qt6::Core`, `astrea-shared-dock`, and `astrea-shared-system`;
`Qt6::Network` is private.
The core contains the controller, navigation, services, and Linux account
implementation, includes the header-only Paper protocol directly, and links
the generated `astrea_settings_backend` target through the public QObject
header. The Settings Rust target is built by the supported CXX-Qt CMake
integration; its generated QObject header is consumed by the C++ composition
root. The shared system target supplies `BluetoothService`; Settings does not
compile Bluetooth production sources or own another BlueZ/D-Bus implementation.
It also supplies the same `AudioService` and `PipeWireAudioBackend` used by
Shell. Settings and Shell own independent process-local service instances,
while PipeWire remains the external authority that synchronizes their state.
Settings does not compile PipeWire audio production sources or define a
Settings-specific audio backend or PipeWire policy.
Settings consumes the shared `NetworkService` for network health, the primary
active connection, traffic rates, Wi-Fi power and scanning, and the visible
Wi-Fi model. The authority chain is NetworkManager system D-Bus,
`NetworkManagerBackend`, reconciled `NetworkManagerState`, typed
`NetworkSnapshot`, and `NetworkService`. NetworkManager owns network truth,
the backend owns D-Bus interaction, state owns reconciled raw properties and
snapshot construction, and the service owns the Qt-facing semantic properties,
power/scan request lifecycle, queued publication, and formatted traffic rates.
`WifiNetworkModel` owns the projected visible network list. Settings does not
access D-Bus or run network utilities. `wifiAvailable` means a Wi-Fi device is selected,
`wifiHardwareEnabled` reflects NetworkManager's hardware/rfkill state,
`wifiEnabled` reflects software power, `wifiPending` tracks a requested power
transition, and `wifiScanning` reflects backend scan progress. Network names
use SSID as presentation identity; `WifiNetworkModel` also carries the exact
ephemeral AccessPoint object path for future operations. That path is not
persistent identity and is not exposed in Settings UI. Active IP, gateway, MAC,
MTU, carrier, and wired speed values are read-only runtime projections.
The core does not link Qt QML, Qt Quick, Quick Controls, LayerShellQt, or a
compositor library.

`Apps/Settings/backend` is intentionally focused. The CXX-Qt QObject only projects
typed Rust state into Qt-compatible properties, emits the existing notify
signals, accepts the existing invokables, and queues completion onto its Qt
thread. Pure Rust owns configuration mutation semantics, capability projection,
typed serde protocol structures, secure endpoint discovery, and one bounded
worker for Unix-socket I/O. JSON is used only at the Typhon wire boundary.

`Apps/Settings/backend/src/theme_config/ThemeConfigStore` is the shared Rust
transaction primitive for `theme.json`. It uses the existing `theme.json.lock`
advisory lock, protects malformed JSON, preserves unrelated fields, and
atomically replaces the file. Both Appearance and Icons domain wrappers use
this store; they never share domain semantics.

The Icons domain is limited to installed Freedesktop icon themes: Rust owns
discovery, `index.theme` metadata, selection, previews, the bounded worker, and
the `system_icon_theme` preference. Its resolver keeps split roots, first
authoritative metadata, Hidden filtering, inheritance, hicolor fallback,
explicit size/scale handling, exact-before-closest lookup, scoped previews,
deterministic sorting, optimistic selection, persisted intent,
newest-request-wins, and live `AstreaIconProvider` invalidation. CXX-Qt remains
the Qt property/signal/invokable boundary. The legacy Settings-only
`icon_theme` key and the Rust-owned `system_icon_theme` key stay separate.

`astrea-settings-ui` is the only `Astrea.Settings 1.0` QML module and registers
the authoritative file list from `qml/CMakeLists.txt`. The application and QML
integration tests consume that same target and generated plugin. The
application additionally links the existing shared core and QML plugin for
compositor-independent shared utilities.

The QML component taxonomy separates reusable interaction from page composition:
`components/controls/` owns interactive primitives, while `components/form/`
owns Settings-specific structural/layout composition. A semantic Qt Quick
Controls type is the preferred base for a new interactive primitive; replace
its visual delegates and retain the framework's pointer, keyboard, touch,
focus, range, and RTL behavior instead of implementing a second input state
machine with `MouseArea`.

`pages/appearance/MaterialPreview.qml` is the reusable Visual Effects preview.
It consumes the effective wallpaper snapshot and Typhon material snapshot,
and requests semantic background blur through the public Qt Wayland-effects
bridge while visible when that capability exists. `MaterialShowcase.qml` is a
deterministic local approximation used only when a live compositor preview
cannot be made. It is not a renderer frame or intensity transport.

`SettingsController.visualEffects` projects two independent Typhon-owned
domains through the same Rust-backed QObject. Phase 2A is
`MaterialConfiguration`; Phase 2B is Material Program selection and parameter
overrides. They share the existing bounded worker and request-ID ownership, but
keep separate Rust state and availability projections.

The Material Program bootstrap uses the atomic `material.program.state.get`
response, which contains catalog and selection captured from one registry
generation. Eclipse then describes the effective program with
`material.program.describe`. Descriptions and mutation completions are accepted
only when registry, effective program, and schema signature still match the
Rust-owned state. A stale-schema rejection is identified by Typhon's structured
`stale_material_program_schema` detail; Eclipse drops edits tied to that schema
and refreshes state and description without rebasing values by parameter name.
The same worker serializes refresh, describe, selection, and complete override
configuration requests.

QML receives catalog names, requested/effective program labels, status, and
typed parameter descriptors as read-only QVariant projections. Registry and
selection generations and the 64-bit schema signature remain in Rust; QML
never constructs or returns schema or persistence identity. Typed invokables
carry scalar, integer, or vector-component edits. Typhon remains the only
qualification, validation, persistence, and rendering authority. Eclipse does
not inspect or render trusted shaders.

Visual Effects retains the Glass ↔ Frosted material position and the Phase 2A
Blur Strength, Saturation, and Noise controls. Those controls configure
Typhon's built-in material independently of Material Program overrides. When a
trusted-local program is effective, the page says that these controls tune the
built-in fallback material. Eclipse keeps the Phase 2A requested configuration
for typed requests and Qt projection; Typhon alone validates, persists,
resolves, and applies the material curve. Eclipse does not mirror either domain
into `theme.json`.

Unit tests link `astrea-settings-core`. Integration tests link both reusable
production targets. No test target lists a production `.cpp` file owned by the
core library.

## Dependency Direction

```text
app -> core -> services -> platform/linux
app -> qml context properties
qml -> presentation and interaction
tests -> production targets and explicit fakes
shared -> compositor-independent utilities and capability-gated Wayland effects
Rust -> migrated backend/domain/system logic such as typed animation state, Typhon protocol, secure discovery, and bounded transport
CXX-Qt -> thin generated Qt boundary and queued projection of migrated Rust backends
C++ -> application composition and remaining unmigrated Qt/system services
```

QML has no filesystem, process, IPC, DBus, or compositor API. Platform access
is implemented in the owning Rust or C++ backend boundary.

## Navigation and Routing

`SettingsNavigationCatalog` owns the authoritative descriptor catalogue:
stable IDs, visible metadata, Page/Hub/Spacer kind, parent relationships, and
optional `pageSource`. The model exposes only sidebar-visible rows while also
providing native lookup, child, ancestor, and first-destination helpers. A
destination is navigable only when it is enabled and has a valid route; a Hub
also requires at least one navigable child. `SettingsController` owns the
current destination, sidebar highlight, selected route, and session history.

`Main.qml` passes the native URL directly to a `Loader`. The catalogue is the
single source of truth for row order and page routing. There is no numeric page
index and no QML route-ID condition. The current routable descriptors are:

```text
qrc:/qt/qml/Astrea/Settings/qml/pages/system/Bluetooth.qml
qrc:/qt/qml/Astrea/Settings/qml/pages/system/Audio.qml
qrc:/qt/qml/Astrea/Settings/qml/pages/system/Internet.qml
qrc:/qt/qml/Astrea/Settings/qml/pages/system/Compositor.qml
qrc:/qt/qml/Astrea/Settings/qml/pages/appearance/Appearance.qml
qrc:/qt/qml/Astrea/Settings/qml/pages/appearance/VisualEffects.qml
qrc:/qt/qml/Astrea/Settings/qml/pages/appearance/Icons.qml
qrc:/qt/qml/Astrea/Settings/qml/pages/appearance/Wallpaper.qml
qrc:/qt/qml/Astrea/Settings/qml/pages/appearance/Dock.qml
qrc:/qt/qml/Astrea/Settings/qml/pages/appearance/Animations.qml
```

Rows without implemented pages remain visible but cannot be selected. The
first navigable sidebar destination follows catalogue order and is Bluetooth.
The preferred application destination remains Compositor while it is
navigable, with the first navigable route as a safe fallback. The sidebar is
flat: `Customization` remains highlighted while its nested Wallpaper or Dock
destination is open. Hub pages render their children from controller metadata,
and the controller maintains a bounded 64-entry Back/Forward history without
duplicate current entries. Leaving a page destroys its local presentation
state.

## Native Ownership

`SettingsController` is the stable QML facade. It delegates navigation to
`SettingsNavigationModel`, profile values to an immutable `SettingsUserProfile`,
resource URL construction to `SettingsIconResolver`, and Dock personalization to
the focused `SettingsDockController`. The latter exposes typed validated
properties, canonical defaults sourced from shared `DockConfig`, debounced
atomic writes, bounded errors, a file watcher for external replacement, and
the bounded Restore Defaults/Undo state. It depends only on the shared
compositor-independent Dock configuration boundary; it does not reach into
Shell, Typhon, or LayerShellQt. QML remains presentation-only: the reusable
slider observes native Qt edits for detents and the Dock page formats values,
while the controller owns persistence and undo.

`SettingsUserProfileProvider` resolves the current username, the readable
AccountsService avatar path, and administrative membership. `AdminGroupDetector`
owns libc/NSS enumeration; `AdministrativeGroupPolicy` recognizes exactly
`wheel` and `sudo`.

`ThemeController` and `SettingsTranslationController` retain their existing
public QML names and semantics, but live under their service ownership paths.

`SettingsController.bluetooth` owns the shared
`Astrea::System::BluetoothService`. The Bluetooth page reads authoritative
power properties and the `BluetoothDeviceModel` and sends service commands;
QML does not own Bluetooth policy or duplicate device state. While the page
exists, it owns the `settings-bluetooth-page` discovery token, including while
power is off. Page destruction releases that token and cancels an active
pairing so an Agent1 request cannot outlive the page that can answer it. Pair,
Trust, and Connect remain separate user actions; the page does not chain them.

`SettingsController.audio` owns a process-local instance of the shared
`Astrea::System::AudioService`. `Audio.qml` consumes its health, volume, mute,
and `AudioOutputModel` properties directly. The shared service owns the cubic
0–150 UI volume scale and maps absolute `setVolume()` requests to PipeWire;
Settings does not calculate deltas, persist audio values, or mirror output
selection. `AudioOutputModel` projects trimmed description, nick, then name as
the common display identity and keeps virtual outputs available. The page
marks only the default reported by PipeWire. Settings Stage 1 covers output
discovery and selection, system volume, mute, service health, and empty or
incomplete states. Input devices, per-application mixing, profiles, routing,
device management, and Spatial Audio controls remain future work.

### Animations backend migration

`SettingsController.animations` remains the authoritative QML-facing property.
`Animations.qml` does not know whether its backend is C++ or Rust. The first
production migration replaces the hand-maintained C++ animation controller and
Typhon client with a stable CXX-Qt 0.10 QObject backed by `Apps/Settings/backend`.
This is an incremental migration pattern, not an all-at-once C++ rewrite:
QML stays presentation, CXX-Qt stays thin, Rust owns the migrated backend
logic, and the remaining C++ composition and unrelated services are deferred.

### Application icon appearance

Rust Appearance is the Settings mutation boundary for `theme_preference`,
`accent`, and `icon_appearance`. It normalizes those values, patches only the
requested key through `ThemeConfigStore` on one bounded/coalescing worker, and
emits `configurationChanged()` only after a successful transaction. The
composition root connects that signal to `ThemeController.reload()`. The
ThemeController watcher and `Components.Theme` continue to expose the live
read-only projection used by the existing QML/Shell/Dock/Bar token system.
Invalid theme preferences resolve to `auto`, invalid icon appearance resolves
to `default`, and empty Accent resolves to `#0a84ff`.

This preference is independent from the legacy Settings-only `iconStyle` and
`iconTheme` fields. Those fields continue to serve Settings navigation icon
colorization and Settings resource resolution through `SettingsIconResolver`.
They do not select the source artwork for application icons. Source artwork is
still resolved by the shared `AstreaIconTheme`/`AstreaIconProvider` XDG icon
pipeline. The shared `AstreaAppIcon` then derives the v1 Monochrome and Tinted
presentations from that resolved artwork, so Dock, Spotlight, and Alt+Tab share
the same live result and Accent Color changes propagate to Tinted icons.

Dark and Clear app-icon modes are intentionally not supported in v1: they
require a richer icon-asset representation and are not approximated with
opacity or darkening filters.

### Icons

`Icons.qml` is a presentation-only installed-theme picker. It consumes the
`SettingsController.icons.iconThemes` descriptor list and never reads the
filesystem, environment, or theme metadata itself. Selecting a card writes
only `system_icon_theme` in `~/.config/AstreaOS/ui/theme.json`; System Default
removes that key. `AstreaIconTheme` applies the preference after explicit
`ASTREA_ICON_THEME` and `QS_ICON_THEME` overrides, while `AstreaIconProvider`
continues to own watcher-driven QIcon reapplication, cache invalidation, and
the shared `themeRevision` update used by Shell, Dock, Alt+Tab, and Settings.

### ThemeController transition

The C++ `ThemeController` remains the live theme reader, filesystem watcher,
and existing Qt projection. Its `save()` only writes the remaining unmigrated
legacy fields: `shell_style`, `icon_style`, `icon_theme`, and
`audio_osd_style`. It preserves `theme_preference`, `accent`,
`icon_appearance`, `system_icon_theme`, compatibility inputs `theme` and
`theme_mode`, and all unknown fields. `applyConfig()` may still read the legacy
compatibility values as fallback. The Visual Effects page no longer calls
`setShellStyle()` or `save()`. `shell_style` remains a temporary legacy
client-chrome compatibility value for current Shell presentation consumers;
it is not the compositor material authority and is not dual-written with
MaterialConfiguration.

The ownership contract is:

```text
ext-background-effect-v1
    = semantic per-surface blur request only
Typhon Blur Policy
    = which surfaces receive canonical background blur
Typhon MaterialConfiguration
    = global appearance of canonical background blur
Typhon Effects engine
    = actual implementation and rendering
Eclipse Visual Effects
    = presentation and user mutation client through astrea.control
```

The Phase 2B Settings UI exposes only Typhon's qualified named Material Program
catalog and typed parameter descriptors. Renderer configuration remains in
Typhon's private material store, never in Eclipse `theme.json`.

The single System Theme entry in Appearance is the built-in Astrea theme card;
there is no persisted preset key or alternate preset catalogue in Phase 1.

### Display output protocol foundation

`SettingsDisplayController` continues to consume one complete typed
`OutputListSnapshot` for `outputs`, configure, confirm, and revert responses.
Output snapshots carry a semantic configuration generation, opaque native mode
IDs, explicit mutation capabilities, and an optional active server transaction.
Mode identity is not reconstructed from the displayed width, height, or refresh
rate. A regular `outputs` refresh can recover a transaction after Settings
restarts.

The Rust Display state owns drafts keyed by output ID and base configuration
generation. It checks mode identity and advertised scale/transform support
before allowing Apply. A newer authoritative generation makes an edited draft
stale; it cannot be silently rebased for Apply. A server mutation rejection
finishes only that request and preserves the last authoritative snapshot and
availability. A failed refresh or transport loss keeps the existing
unavailable behavior and clears stale output data. The shared `ClientWorker`
still admits one request at a time.

The protocol encodes `outputs.configure`, `outputs.configure.confirm`, and
`outputs.configure.revert`, but the current Typhon native output runtime
advertises mode, scale, and transform mutation as unsupported. It has no safe
runtime KMS modeset and rollback owner yet. The Settings API is ready for a
later integration, while `Display.qml` remains a read-only projection with no
mutation controls or local rollback timer.

## Exclusions

Settings has no Quickshell import, LayerShellQt dependency, Hyprland command,
private Typhon socket, compositor backend, persistence for the Compositor
preview, or shell command execution. Animations and Visual Effects use the
existing public Astrea `astrea.control` v1 boundary described above. The shared public Wayland
effects module is a narrow Qt-owned child-surface bridge; it is independent of
Typhon and falls back cleanly when unsupported. The Dock page is a native route
under the Customization hub and its preview is presentation-only; it does not
import resident Dock QML or implement a second schema. Performance and More
Settings are visible but unavailable hubs until they receive navigable children.
