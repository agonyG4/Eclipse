# Astrea Wallpapers

A wallpaper manager for AstreaOS, written in Rust on the Astrea SDK. It shows
the static Paper library and the animated engine library in one place,
organizes wallpapers into groups, rotates a group on a timer, and edits the
user properties of animated (Wallpaper Engine) wallpapers.

## Structure

The app has no C++ of its own. Rust owns `QGuiApplication` and the QML engine
through `cxx-qt-lib`, and QML handles presentation only. `AstreaSDK::Core`
supplies `Astrea.Shared`, icons and the live theme through its C ABI
(`AstreaSDK/CApi.h`).

The interface is built from the `Astrea.Shared` app components, the same
ones Settings uses: page header, form card, select, toggle, slider, text
field, dialog, hover tooltip and empty state. Its context menu is the
Eclipse menu (`AppActionMenu`): a separate popup surface with compositor
blur, like the shell's own menus. Only the
wallpaper grid, tile and properties sheet are specific to this app.

| File | Responsibility |
|---|---|
| `src/main.rs` | Single instance, SDK initialization, QML load |
| `src/bridge.rs` | The `Wallpapers` QML singleton. It forwards commands and exposes JSON snapshots |
| `src/worker.rs` | Worker thread that owns all state, blocking IPC and the rotation timer |
| `src/paper.rs` | Client of the Shell's Paper socket (`wallpaper <action> <json>`) |
| `src/engine.rs` | Client of the optional engine through `waywallen-switch --json` |
| `src/settings.rs` | Engine settings in Waywallen's `config.toml` and app preferences |
| `src/groups.rs` | Groups and rotation policy, saved atomically |
| `src/instance.rs` | Per-user socket. A second launch shows the existing window |

## Behaviour

- Pictures are applied through Paper, which applies them globally with the
  selected fit. The engine's texture replaces Paper on the native Typhon
  display, so choosing a picture also stops animated playback.
- Animated wallpapers (scene, video and web projects, plus Steam Workshop
  images) are applied to every `Typhon-native-*` display, or to the one that
  is selected. Choosing one restarts an engine that was stopped.
- The animated library is the one Waywallen indexed (its Wallpaper Engine
  workshop and project folders). While the daemon is not running, the app
  reads that catalog directly and read-only from
  `$XDG_DATA_HOME/waywallen/waywallen-v2.db` (override:
  `ASTREA_WAYWALLEN_DB`). Choosing an animated wallpaper then starts the
  installed provider service through the plugin's lifecycle helper, waits
  for the native display and applies it.
- The engine runs only while an animated wallpaper is applied. Choosing a
  picture or Stop shuts the provider service down through the plugin's
  lifecycle helper, which also turns off its session activation, so nothing
  of the plugin keeps running behind a static wallpaper. At launch, a daemon
  that is running with nothing to play is shut down too. Pause keeps it
  running so playback can resume.
- The Settings tab (also the sliders button on the engine bar) sets the frame-rate
  limit of every renderer, wallpaper audio and volume, and what the engine
  does while an app is fullscreen, maximized or focused, or on battery
  (keep playing, pause or stop). These live in Waywallen's own
  `config.toml` (override: `ASTREA_WAYWALLEN_CONFIG`). The daemon rewrites
  that file itself, so the app edits it only while the daemon is stopped
  and restarts a running engine around the save.
- After an animated wallpaper is applied, its rendered frame becomes the
  static desktop picture, as Wallpaper Engine does on Windows, so the lock
  screen, overview and a stopped engine match it. The frame comes from
  Typhon (`astreactl wallframe snapshot`), without windows, and is imported
  into Paper. The picture made for the previous wallpaper is removed, and
  these pictures are not listed under Pictures. It can be turned off in
  Settings; app preferences are kept in `settings.json` next to the
  groups file.
- A group can mix pictures and animated wallpapers. Rotation is either manual
  or timed (1 minute to 1 day), sequential or shuffled. A shuffled rotation
  shows every item once per pass and never repeats an item across passes.
  Items whose wallpaper has disappeared are skipped.
- Closing the window while a timed group is playing keeps the process running
  without a window, and the QML scene is unloaded. Launching the app again
  shows the window. `astrea-wallpapers --background` starts without a window
  and exits when there is nothing to rotate.
- Groups are stored in `$XDG_CONFIG_HOME/astrea/wallpapers/groups.json`
  (override: `ASTREA_WALLPAPER_GROUPS`). The Paper endpoint follows
  `ASTREA_SESSION_INSTANCE`, as in Settings (override: `ASTREA_PAPER_ENDPOINT`).
  The engine client is taken from `ASTREA_WAYWALLEN_SWITCH`, then from the
  installed plugin, then from `PATH`, then from the sibling of a running
  same-user daemon.

## Build and test

`cmake --build build/release --target astrea-wallpapers` builds the SDK and
then runs Cargo. For a standalone Cargo build, point `ASTREA_SDK_LIB_DIR` at
the directory that contains `libAstreaSDKCore.so` (by default
`build/release/SDK`). The binary carries an rpath to that directory unless
`ASTREA_SDK_NO_RPATH` is set, which packagers should set.

```sh
CARGO_TARGET_DIR=/mnt/Aether/Desktop/GitHub/Eclipse-target/wallpapers cargo test --locked
```

The unit tests cover group and rotation policy, Paper and engine JSON
projection, property parsing and URL handling.
