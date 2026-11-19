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
    cargo fmt --manifest-path "$manifest" -- --check
    cargo clippy --locked --manifest-path "$manifest" --all-targets -- -D warnings
    cargo test --locked --manifest-path "$manifest"
}

run_rust_gate Shell/Spotlight/backend/Cargo.toml
run_rust_gate Apps/Settings/backend/Cargo.toml
run_rust_gate shared/backend/Cargo.toml
