#!/usr/bin/env bash
set -euo pipefail

script_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
project_root="$(cd -- "$script_dir/../.." && pwd)"
source "$script_dir/set-build-output-env.sh"

cd -- "$project_root"
printf 'Cargo target directory: %s\n' "$(realpath -m "$CARGO_TARGET_DIR")"
printf 'Cargo home: %s\n' "$(realpath -m "$CARGO_HOME")"
printf 'Temporary directory: %s\n' "$(realpath -m "$TMPDIR")"
rustc --version
cargo --version

run_rust_gate() {
    local manifest="$1"
    shift
    cargo fmt --manifest-path "$manifest" -- --check
    cargo clippy --locked --manifest-path "$manifest" --all-targets "$@" -- -D warnings
    cargo test --locked --manifest-path "$manifest" "$@"
}

run_core_policy_gate() {
    local source="$1"
    local test_binary="$CARGO_TARGET_DIR/$2"

    rustfmt --edition 2024 --check "$source"
    clippy-driver --edition=2024 --test -D warnings -o "$test_binary" "$source"
    "$test_binary"
}

run_rust_gate Shell/Spotlight/backend/Cargo.toml
run_rust_gate shared/theme/config/Cargo.toml --features ffi
run_rust_gate Apps/Settings/backend/Cargo.toml
run_core_policy_gate shared/core_policy.rs astrea-core-policy-tests
run_core_policy_gate Shell/Paper/core/wallpaper_descriptor_policy.rs astrea-paper-policy-tests
run_core_policy_gate Shell/Topbar/core/bar_status_order_policy.rs astrea-bar-order-policy-tests
run_rust_gate shared/backend/Cargo.toml
