#!/bin/bash
set -euo pipefail
export RUSTUP_HOME=/build/rustup CARGO_HOME=/build/cargo PATH=/build/cargo/bin:$PATH
command -v cargo >/dev/null || curl -sSf https://sh.rustup.rs | sh -s -- -y --profile minimal --default-toolchain 1.99.1
at() {
  [ -d "$1/.git" ] || git init -q "$1"
  git -C "$1" fetch -q --depth 1 "$2" "$3" && git -C "$1" checkout -q FETCH_HEAD
}
cd /build
at rattlecraft https://github.com/codejunkie99/rattlecraft.git main
at rune-upstream https://github.com/anomalyco/rune.git "$(grep -oP "RUNE_REF \|\| '\K[0-9a-f]{40}" rattlecraft/.github/workflows/ci.yml | head -1)"
cd rattlecraft
cargo +1.99.1 run --release -j "${JOBS:-10}" --manifest-path ../rune-upstream/Cargo.toml -p rune-cli --bin rune -- \
  bundle --manifest-path rune-app/Cargo.toml --out-dir /build/debs --format deb --category Graphics
