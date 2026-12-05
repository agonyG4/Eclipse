# Astrea SDK Architecture V1 (M0)

## Scope and interface classes

The installable SDK package in M0 is intentionally limited to `AstreaSDK::Core`:
the Qt Core/Gui/Qml/Quick dependency surface, the existing `Astrea.Shared` QML
module, icon rendering and theme discovery, and the C++ engine initializer.
`AstreaAppIcon`, `ShellMaterialTheme`, and the `image://astrea-icon/` provider
remain the existing implementation; M0 does not replace their rendering or
theme code.

The C++ public header is `AstreaSDK/Core.hpp`. Call
`AstreaSDK::Core::initializeQmlEngine(engine, &error)` once before loading QML.
It registers the `astrea-icon` provider and publishes it as the
`AstreaIconProvider` QML context property used by `AstreaAppIcon` for theme
revision updates. Repeating the call is safe. A conflicting image-provider ID
is an initialization error. An already registered Astrea provider is reused.

`Astrea.Shared` is the only module in this package intended as a public M0 QML
surface. Existing `Astrea.System` and `Astrea.Effects` URIs are preserved for
Eclipse's internal applications, but they are not part of `AstreaSDK::Core`.
They are experimental in-tree interfaces without an independent SDK support
promise. System services and Wayland effects are future, separately qualified
modules.
Shell composition, Settings controllers, generated protocol objects, Typhon
clients and authentication, system backends, and all other Shared headers are
internal implementation details. No private Shared headers are installed.

## Ownership and lifetime

The application creates and owns its `QGuiApplication` and `QQmlEngine`. The
SDK allocates `AstreaIconProvider` only when the engine has no provider under
`astrea-icon`; `QQmlEngine::addImageProvider` transfers ownership to that
engine. The initializer also places the same engine-owned object in the root
QML context as `AstreaIconProvider`. Keep the engine alive while QML objects
that use `Astrea.Shared` are alive, and do not manually delete the provider.
Destroying the engine destroys its registered image provider.

The icon provider retains the existing process-wide Qt icon-theme integration
and filesystem watchers. Its theme revision changes invalidate QML icon URLs;
the SDK does not create another theme service or watcher. Theme-dependent
presentation properties in `AstreaAppIcon` can consume an application's
optional `ThemeController` context property. The SDK initializer does not
create or own that application-specific controller.

## Package and dependency graph

`AstreaSDK::Core` is the installed shared facade. It links the existing static
`astrea-shared-core` implementation and statically imports its generated QML
plugin. The plugin packages `Astrea.Shared` QML resources, including the
rounded-icon shader. Keeping Qt's generated resource object targets inside the
SDK shared library avoids exporting build-tree-only target names and means
consumers link only the facade; the plugin remains statically registered with
Qt when the SDK library loads.

The installed package resolves Qt 6.8 or later's Core, Gui, Qml, and Quick
targets. Qt ShaderTools is needed by Eclipse at build time to compile the
existing shader; it is not part of the public link interface. SDK Core does
not link PipeWire, BlueZ, Rust/CXX-Qt, LayerShellQt, Wayland, or Typhon.
Installation uses ordinary CMake archive, include, and package locations
under the caller's `CMAKE_INSTALL_PREFIX`. Exported target locations are
relative to the package prefix, so the installation can be moved.

## Installation and independent use

Configure Eclipse in SDK-only mode with a desired install prefix, then build
and install the standalone SDK. SDK-only mode configures Shared Core and the
SDK without probing LayerShellQt, Wayland, PipeWire, or CXX-Qt/Cargo. For
example:

```sh
export CARGO_TARGET_DIR=/mnt/Aether/Desktop/GitHub/Eclipse-target
export TMPDIR=/mnt/Aether/Desktop/GitHub/tmp
export XDG_CACHE_HOME=/mnt/Aether/Desktop/GitHub/cache
cmake -S /home/agony/GitHub/Eclipse \
  -B /mnt/Aether/Desktop/GitHub/Eclipse-build \
  -DASTREA_BUILD_SDK_ONLY=ON \
  -DCMAKE_INSTALL_PREFIX=/opt/astrea
cmake --build /mnt/Aether/Desktop/GitHub/Eclipse-build \
  --target astrea-sdk-core
cmake --install /mnt/Aether/Desktop/GitHub/Eclipse-build \
  --component AstreaSDK
```

An independent consumer can use standard package discovery and Qt targets:

```cmake
find_package(AstreaSDK CONFIG REQUIRED)
find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Qml Quick)

target_link_libraries(my-app PRIVATE
    AstreaSDK::Core
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick
)
```

Create the application's `QGuiApplication` and `QQmlEngine`, call
`AstreaSDK::Core::initializeQmlEngine(engine, &error)`, and then load QML that
imports `Astrea.Shared`. Add Qt QML runtime modules to the deployed application
according to the application's Qt deployment process. `SDK/examples/sdk-consumer`
is the package-install integration consumer and does not refer to Eclipse
source-tree paths.

### App components

`Astrea.Shared` carries the Settings component set, so every Astrea app
looks and behaves like Settings without copying QML. Settings keeps its old
names only as thin facades that pass its theme to these types.

| Type | Purpose |
|---|---|
| `AppSelect` | Drop-down (`label`, `options`, `selectedIndex`, `selected(index)`) |
| `AppSearchableSelect` | Searchable drop-down over `{id, name}` options |
| `AppToggle` | Switch (`checked`, `toggled(targetChecked)`) |
| `AppSlider` | Qt Quick `Slider` with value tooltip, value label and detent |
| `AppTextField` | Themed single-line field (`monospace` for technical values) |
| `AppButtonCapsule`, `AppFloatingButton`, `AppDualButton` | Capsule, floating and two-part buttons |
| `AppFocusRing` | Keyboard focus outline for custom controls (`active`, `target`, `controlRadius`); built into the buttons and `AppToggle`, themed by `focusRing`, `focusRingWidth` and `focusRingGap` |
| `AppHoverTooltip` | Delayed hover hint (`targetItem`, `requested`, `label`) |
| `AppActionMenu` | The Eclipse context menu for apps: `popup(x, y, [{text, glyph, action}])`. It opens in its own popup surface (xdg_popup), may leave the window, and in the Transparent and Frosted styles is tinted glass over a compositor blur, as on other systems |
| `ShellActionPopup` | The same menu drawn inside a shell surface (Start menu), on the shell material |
| `AppContextMenu`, `AppContextMenuAction`, `AppContextMenuDivider` | The Settings in-window menu, kept for Settings |
| `AppDialog` | Modal dialog (`title`, `message`, custom content, `acceptText`, `destructive`) |
| `AppSettingRow`, `AppPageHeader`, `AppEmptyState`, `AppStatusDot`, `AppDivider` | Form rows, page titles and feedback |
| `AppDisplayLabel`, `AppTextLabel` | Labels bound to a typography role |

Each type takes an optional `theme` (an `AppTheme`) and defaults to
`AppThemeDefault`. Floating surfaces (select lists, dialogs) use the
popup material, because `cardBg` is a translucent tint meant for a window
surface.

### Live theme and the C ABI

`AstreaSDK::Core::initializeTheme(engine, &error)` publishes an engine-owned
`ThemeController` as the `ThemeController` context property. It reads and
watches the user's `theme.json`, so `AppTheme`, `AppThemeDefault` and every
`Astrea.Shared` control follow light/dark mode, accent and typography without
the application linking private Shared headers. Repeated calls reuse it; a
foreign object under that name is an error.

Applications written in Rust (CXX-Qt) use the C ABI in `AstreaSDK/CApi.h`:
`astrea_sdk_initialize_qml_engine(engine, ASTREA_SDK_ICONS | ASTREA_SDK_THEME,
error, size)` takes the application's `QQmlEngine` or `QQmlApplicationEngine`
as an opaque pointer, and `astrea_sdk_set_keep_running_without_windows()`
lets an app keep background work alive after its last window closes.
`Apps/Wallpapers` is the reference Rust consumer: it owns its
`QGuiApplication` and engine through `cxx-qt-lib` and has no C++ of its own.

### Launcher controls

Import `Astrea.Shared` to compose a launcher using `ShellSearchField`,
`ShellMaterialTheme`, `ShellAppRow`, and `ShellAppTile`. Rows and tiles accept
an app record with `name` and `icon`. They use `ShellAppEntryIcon` and its
`AstreaAppIcon` fallback. Their properties expose colors, corner radius, icon
size, and text styling.

`ShellActionItem` is the base for custom delegates and shortcuts. It exposes
hover, press, focus, and accessible activation. Connect `activated()` to the
consumer's action. With `acceptsContextMenu` enabled, right-click or Shift+F10
emits `contextRequested(x, y)` in item-local coordinates. It is enabled by
default on app rows and tiles.

Use `ShellAvatar` for a circular image with a glyph fallback and
`ShellActionGlyph` for shell action icons. `ShellActionPopup` opens at local
coordinates with `popup(x, y, entries)` and emits `triggered(action)`.
Entries supply `text`, an optional `glyph`, and `action`. An entry without text
creates a separator. Consumers own launcher layout, app data, and dispatch
of actions.

`ShellAppHover` selects a tooltip or window preview for an app item. Supply
your tooltip and preview surfaces, a `windowEntries(taskKey)` callback, and
set `previewsEnabled` to enable previews. Configure `minimumEntries`, `edge`,
and `outputGeometry` for the panel. Call `present(taskKey, label, anchor)`
when hover activates, using an output-local anchor. Call `refreshPreview()`
when the open preview's window list changes. It returns false when the preview
is no longer eligible, so the panel can run its dismissal behavior. Consumers
own pointer tracking, hover timers, and window data.

`ShellReorderDrag` handles the lifetime of an app drag. Declare it inside
the item that receives the left-button gesture. The shared threshold is eight
pixels by default. Observe `started`, `moved`, `dropped`, and `canceled` to
update the preview or commit a drop. Signals report scene coordinates and
`moved` and `dropped` also report the displacement from the press.
Surfaces with an existing press-and-hold gesture can set `pointerEnabled` to
false and call `begin`, `update`, `finish`, and `cancel` directly. Consumers
own layout, destination selection, and persistence.

`ShellReorderModel` holds the state of a live reorder: lay each item out at
`slot(index)` and the others slide toward the slot under the pointer while one
is dragged, as in Launchpad. Give it the `viewport` the pointer is mapped into
and an `indexAt(point)` function; persist the result in `moveRequested(id,
target)`. Set `reorderModel`, `itemIndex` and `itemId` on each item's
`ShellReorderDrag` to drive it; a running drag is then never stolen by a
surrounding scroll view. `externalTarget` hands the drag to another surface as
it runs, such as the Dock (`beginExternalDrag`, `moveExternalDrag`,
`finishExternalDrag`, `cancelExternalDrag`); an accepted drop emits
`externalDropped(id)`. `ShellReorderGhost` is the dragged app's icon at the
pointer: place it in the viewport above clipped views and hide the dragged
item itself.

Merging (Launchpad folders): `mergeSlotAt(point)` returns the slot whose
icon centre is under the pointer; held there `mergeDelay` ms it becomes
`mergeIndex` and the drop emits `mergeRequested(id, target)`. `reorderDelay`
keeps the others from sliding until the pointer rests, so an icon's centre
can be reached. A drop outside every item emits `releasedOutside(id)`;
`externalAllowed(id)` and `mergeAllowed(id)` filter what may leave or merge.
`ShellAppFolderIcon` draws a folder tile from its apps (2x2, or 3x3 beyond
four), and the ghost draws one for a `{folder: true, apps}` record.

## Versioning and compatibility

The package currently reports version 0.1.0 and is pre-1.0. Its C++ and QML
interfaces may change between M0 and a 1.0 release. The generated CMake version
file advertises only an exact version match; consumers that specify a package
version must select the version they built against. Before 1.0, source and ABI
compatibility across releases is not promised. A future 1.x policy should
version the public API deliberately and preserve compatible changes within a
major release.

## Cross-process ownership and capability boundaries

M0 SDK Core is in-process Qt/QML and icon/theme functionality. It creates no
daemon and does not connect to Typhon. Eclipse Shell, Settings, and other
services retain their existing process ownership and IPC responsibilities.
The Typhon tree contains public read-oriented compositor protocol paths as
well as authenticated action and capability protocols; authentication is
performed by internal clients against the compositor connection. Neither
those clients, generated Wayland objects, authentication helpers, nor
privileged operations are exported by Core. This package grants no compositor
capabilities and exposes no generated Wayland handles.

System services, Wayland effects, and narrowly scoped compositor integration
remain future modules. Their migration requires explicit public APIs,
dependency and capability reviews, and independent-consumer tests; it must not
expand Core's dependency surface implicitly.

For M1, first separate the `Astrea.System` QML registration from the current
backend aggregate, then publish only service models whose process owner,
transport, and runtime dependencies are explicit. Evaluate `Astrea.Effects`
as a separate optional module that describes compositor capabilities without
exporting generated Wayland objects or authentication helpers. Keep both URIs
unchanged while introducing those packages; consumers can migrate by adding
the appropriate package target rather than by gaining the modules through
`AstreaSDK::Core`.

## Verification and qualification

The focused `astrea-sdk-install-consumer-test` installs only the SDK component
to a build-tree prefix, independently configures and links the example using
`find_package(AstreaSDK CONFIG REQUIRED)`, imports `Astrea.Shared`, renders a
fixture icon through the registered provider, checks the unknown-icon provider
result and QML fallback, checks idempotent initialization and engine ownership,
then relocates the install prefix and repeats configure/build/run with
`QT_QPA_PLATFORM=offscreen`.

The existing `astrea-icon-provider-test` and `astrea-app-icon-qml-test` cover
the current implementation's icon resolution and QML rendering in the Eclipse
build. The SDK integration test qualifies the installed static-link package
with the configured local Qt toolchain and offscreen platform. It does not
qualify every Qt distribution, platform plugin, packaging format, production
compositor, or runtime deployment layout. Existing Shell and Settings tests
remain the regression checks for their consumers.

SDK-only configuration also registers `astrea-sdk-only-configure-test`. It
configures a nested SDK-only build with PkgConfig, LayerShellQt, and CXX-Qt
package discovery disabled and FetchContent disconnected. The probe build is
placed under the active CMake binary directory. SDK-only mode requires Qt
Core, Gui, Qml, Quick, and ShaderTools; Test is required only when focused
tests are enabled.

## Shared icons (2026-11-02)

`AstreaSDK::Core` now owns the Freedesktop icon catalog and the optional
file-icon service previously implemented in Orbit. Public headers are
`AstreaSDK/IconThemeCatalog.hpp`, `AstreaSDK/IconThemeService.hpp` and
`AstreaSDK/FileIconProvider.hpp`. The catalog is a value object with mutable
lookup caches: use it on one thread or synchronize access. The file service
and its provider run on the GUI thread. All caches are per process.

The named `image://astrea-icon/` provider uses the same catalog as the file
service, with Qt as a platform fallback. It monitors the shared catalog's active theme directories and invalidates Qt's pixmap cache after asset replacement. Its existing theme configuration,
8 MiB positive cache and bounded negative cache remain compatible. Asset selection now follows the shared catalog, including user-root priority for duplicate content and declaration order for equal directory distances; it no longer inherits those Qt loader quirks. The file
service preserves ordered candidates, MIME and special-directory identities,
symbolic assets, emblems, installed light/dark variants and theme-directory
invalidation. Its rendered-image cache now has an 8 MiB budget instead of a
fixed image count. File selection prefers `desktop_icon_theme`, then
`system_icon_theme`; `icon_theme` remains unrelated to desktop file icons.
Named-provider selection keeps its existing environment/persisted/qt6ct
precedence. Migration does not collapse these distinct configuration keys.

Initialize ordinary SDK support before constructing optional file services:

```cpp
// service must outlive engine; declaring its owner first preserves that order.
std::unique_ptr<AstreaSDK::IconThemeService> icons;
QQmlEngine engine;
QString error;
if (!AstreaSDK::Core::initializeQmlEngine(engine, &error))
    return reportError(error);
icons = std::make_unique<AstreaSDK::IconThemeService>();
if (!AstreaSDK::Core::initializeFileIcons(engine, *icons, &error))
    return reportError(error);
```

`initializeFileIcons` explicitly installs `image://astrea-icons/` and the
`AstreaFileIcons` context property. Repeated initialization with the same
service is safe; an occupied provider name or a different service is an error.
It does not transfer service ownership. The provider holds a guarded reference
and returns an empty image if the service has already been destroyed.

`AstreaIcon` is the shared QML renderer: source URL or theme name, physical
source size, DPR, optional shader presentation and fallback text.
`AstreaAppIcon` retains its public identity aliases and initials as a thin
adapter. `AstreaFileIcon` uses original colors and no rounding by default,
accepts `thumbnailSource` and optional `emblemSources`, and shows the ordinary
icon until a thumbnail is Ready. It creates its thumbnail Image only when
requested. `sourceSize` can explicitly preserve large file-icon decode sizes
without changing the named-provider request bounds.

Thumbnail generation, disk caches, cancellation and visible-range scheduling
remain separate services; no thumbnail generator is linked into Core.
Explorer retains its existing preview upgrade/cover logic and uses the common
file-icon renderer underneath it. Existing Orbit C++ names and both provider
URLs remain compatibility adapters, with no duplicate resolution code.

### Exact file-icon physical extent

File-icon targets round `logical extent × DPR` upward, matching Qt Quick's
requested source size. Asset selection still uses logical size and DPR, while
the selected asset is rasterized directly at the physical extent. This avoids
a second QIcon DPR conversion (91 logical pixels at 1.75× now fills 160 physical
pixels rather than returning 159). Small raster assets retain QIcon's existing
no-upscale behavior; SVGs can fill the full requested canvas. Rendered cache
keys and the 8 MiB budget remain unchanged.
