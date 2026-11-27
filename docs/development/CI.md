# Eclipse CI and local quality gates

The protected status is `CI / required`. Branch protection should require that check for pull requests and changes to `main`. The workflow runs for pull requests, pushes to `main`, and manual dispatch. It has `contents: read` permissions, cancels only superseded pull-request runs, and has an always-running aggregator so a skipped or canceled dependency cannot look like a successful required check.

## Prerequisites

The project requires CMake 3.24 or newer, Ninja, Qt 6.8 or newer, a C++20 compiler, Wayland client/server development files and scanner, Python 3, and stable Rust. The hosted workflow installs the Qt 6.8.3 base distribution with the pinned Qt action, including QtWayland, then builds the pinned Qt 6 LayerShellQt 6.4.5 release with Extra CMake Modules 6.14.0. Eclipse's production CMake contract requires LayerShellQt >= 6.4.5 and a `wayland-client` development target. The workflow never uses Ubuntu 24.04's Qt 5 `liblayershellqtinterface-dev` package. It verifies the installed version and that `qmllint` is available; CMake/QML configuration remains the authoritative proof that Eclipse's required Qt components are usable. Native Wayland packages are installed explicitly.

At runtime, `astrea-shell` uses Qt's existing Wayland display to round-trip the
registry and prove that the compositor advertises `zwlr_layer_shell_v1` before
loading any QML surface. A missing protocol is a startup failure; the shell does
not fall back to ordinary Qt windows. The status response reports this proof as
`layerShell.waylandBackend` and `layerShell.protocolAdvertised`, while the
per-surface fields describe configuration requests rather than compositor
configure acknowledgements.

Eclipse intentionally does not call LayerShellQt's process-global
`Shell::useLayerShell()` switch. In the supported LayerShellQt 6.4.5 API,
`Window::get()` creates and attaches the per-window layer-shell integration;
the global switch only changes `QT_WAYLAND_SHELL_INTEGRATION` and is unnecessary
for this explicit ownership model.

The local commands use the tools already on `PATH`. A temporary Ninja binary is sufficient when a distribution package is unavailable.

## Canonical CMake presets

The root `CMakePresets.json` defines exactly these configure, build, and test presets:

- `debug`: Debug, Typhon enabled.
- `release`: Release, Typhon enabled.
- `clang`: Debug with explicit `clang` and `clang++`, Typhon enabled.
- `asan`: Debug with AddressSanitizer enabled and UBSan disabled.
- `ubsan`: Debug with UBSan enabled and ASan disabled.
- `no-typhon`: Debug with Typhon disabled.
- `no-layer-shell`: Debug with LayerShellQt explicitly disabled for non-production/test builds.

All presets use Ninja and enable `BUILD_TESTING` and `ASTREA_BUILD_TESTS`. The
`debug` preset writes to `/mnt/Aether/Desktop/GitHub/Eclipse-build`.
`clang`, `asan`, `ubsan`, `no-typhon`, and `no-layer-shell` use stable
sibling build directories under `/mnt/Aether/Desktop/GitHub`. Before invoking
one of these development presets directly, set its Cargo and cache paths:

```sh
export ASTREA_CARGO_TARGET_DIR=/mnt/Aether/Desktop/GitHub/Eclipse-target
export ASTREA_CARGO_HOME=/mnt/Aether/Desktop/GitHub/cargo-home
export ASTREA_TMPDIR=/mnt/Aether/Desktop/GitHub/tmp
export ASTREA_XDG_CACHE_HOME=/mnt/Aether/Desktop/GitHub/cache
export CARGO_TARGET_DIR="$ASTREA_CARGO_TARGET_DIR"
export TMPDIR="$ASTREA_TMPDIR"
export XDG_CACHE_HOME="$ASTREA_XDG_CACHE_HOME"
```

`tools/ci/run-cmake-gate.sh` sets these paths before configuring, building, or testing and prints the resolved build/output directories. On hosted CI, the workflow sets them and `ASTREA_CMAKE_BUILD_ROOT` under the runner's temporary directory, and the gate passes the resolved binary directory with `-B`. The five normal presets require LayerShellQt and receive its prefix through standard `CMAKE_PREFIX_PATH` discovery. CTest runs with one job and prints output on failure. The total test count is intentionally not part of the contract.

For a Release build to run from the local Eclipse checkout, use the `release`
preset directly. It writes to `build/release` in the checkout and uses the
normal local dependency environment.

```bash
cmake --preset release
cmake --build --preset release -j"$(nproc)"
```

For SDK work without compositor or system-backend dependencies, configure with `-DASTREA_BUILD_SDK_ONLY=ON`. This path requires Qt Core, Gui, Qml, Quick, and ShaderTools, and reaches the SDK and its focused icon, QML, configure, and install-consumer tests before any LayerShellQt, Wayland, PipeWire, or CXX-Qt/Cargo probing.

## Local gates

Run the fast gates while iterating:

```text
tools/ci/run-rust-gate.sh
tools/ci/run-qml-gate.sh
```

The Rust gate prints its Aether Cargo/cache paths and `rustc`/`cargo` versions, then runs locked format checking, clippy with `-D warnings`, and tests for `Shell/Spotlight/backend`, `Apps/Settings/backend`, and `shared/backend`. It also checks and tests the standalone shared core, Paper descriptor and Topbar order policies with `rustfmt` and `clippy-driver`; their test binaries are written under `CARGO_TARGET_DIR`. The QML gate reuses `/mnt/Aether/Desktop/GitHub/Eclipse-build` locally and builds the generated `astrea-shell_qmllint` and `astrea-settings-ui_qmllint` targets with `QT_QPA_PLATFORM=offscreen`; those targets own the authoritative QML file registration for Shell, Dock, AltTab, Spotlight, and Settings. `tools/ci/set-build-output-env.sh` centralizes local Aether paths; hosted workflow steps explicitly override them with runner temp paths. `ASTREA_CMAKE_BUILD_DIR` can select another build directory under that configured output root.

Run the complete local contract with:

```text
tools/ci/run-all-local.sh
```

It sets the shared Aether output environment, runs the JUnit helper tests, Rust, QML, and then `debug`, `release`, `clang`, `asan`, `ubsan`, `no-typhon`, and `no-layer-shell` sequentially. Individual CMake runs are available with `tools/ci/run-cmake-gate.sh <preset>`. Unknown preset names return exit status 2.

Each CMake gate creates a unique mode-0700 `XDG_RUNTIME_DIR` under its configured temporary directory, cleans it with a trap, configures with the matching preset, builds, runs serial CTest, writes `ctest.junit.xml` in the preset's binary directory, and validates that report. The five Typhon-enabled presets must build these concrete targets before the full build:

```text
typhon-protocol-integration-test
typhon-shortcut-protocol-integration-test
shell-unified-runtime-integration-test
```

Their CTest identities therefore cannot silently downgrade to skipped tests. The `no-typhon` preset must report exactly those three identities as skipped and no others. The standard-library validator rejects malformed or empty JUnit, duplicate testcase identities, failures, errors, missing required tests, unexpected skips, and missing or extra no-Typhon skips.

## Reproducing a failure

Run the same named gate locally. For example:

```text
tools/ci/run-cmake-gate.sh asan
```

Inspect the configured build directory's `Testing/Temporary/LastTest.log`, `ctest.junit.xml`, and `CMakeCache.txt`. The workflow uploads these files only when a CMake matrix job fails, with five-day retention; successful compiled output is not uploaded. ASan and UBSan are mandatory matrix entries and are not allowed to continue on error.

The CI matrix may run configurations concurrently because each has an isolated build directory. Tests within each configuration remain serial to avoid fixed runtime-socket collisions.

## Hosted workflow policy

Checkout, Qt installation, and diagnostics upload actions are pinned to immutable full commit SHAs with release comments. The workflow uses `actions/upload-artifact` v7.0.1 for failure-only CMake diagnostics with five-day retention. Every checkout sets `persist-credentials: false`; no action cache is enabled.

The policy job runs `tools/ci/check-workflow-policy.py`, whose standard-library unit tests cover forbidden events, write permissions, job-level permission overrides, mutable action references, short SHAs, secret expressions, comments, full SHAs, and local actions. The workflow does not use `pull_request_target`, write permissions, privileged jobs, mutable action references, or secrets.

Repository whitespace is checked against committed history rather than an empty post-checkout worktree. The policy job dispatches `tools/ci/check-git-whitespace.sh` as follows:

- pull requests: `pr BASE HEAD`, using the merge-base range;
- pushes: `push BEFORE HEAD`, with the all-zero new-ref SHA falling back to commit checking;
- manual dispatch: `commit HEAD`.

The policy job also runs helper tests, shell syntax checks, preset listing, and actionlint if it is already installed. When actionlint is unavailable, manual workflow validation is recorded in the qualification report. Local policy and whitespace checks are available with:

```text
python3 tools/ci/check-workflow-policy.py .github/workflows/ci.yml
tools/ci/check-git-whitespace.sh commit HEAD
```
