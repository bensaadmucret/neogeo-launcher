#!/bin/sh
# Builds librashader (https://github.com/SnowflakePowered/librashader, MPL-2.0) from source as a shared
# library with only its OpenGL runtime, for the launcher's slang shader support (src/present.cpp).
# The launcher opens build/deps/librashader/librashader.so at run time; without it there are no shaders.
# Needs Rust (cargo) and network access once; the source archive is checked against its SHA-256.
# Build paths (home folder, cargo registry) are remapped, so the library contains no local paths.
#   tools/build_librashader.sh            -> prints the library path
set -eu
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
DEPS="$ROOT/build/deps"
VERSION=0.12.1
SHA256=dfa1098ac5bda745bf0e0fc4797b0af441baaaae4b3c7f2982503d468cec9548
OUT="$DEPS/librashader"
SRC="$DEPS/librashader-librashader-v$VERSION"
mkdir -p "$DEPS" "$OUT"
STAMP="$VERSION-remap2"
if [ -f "$OUT/librashader.so" ] && [ -f "$OUT/version-$STAMP" ]; then echo "$OUT/librashader.so"; exit 0; fi
TGZ="$DEPS/librashader-$VERSION.tar.gz"
if [ ! -f "$TGZ" ]; then
    curl -fsSL -o "$TGZ.part" "https://github.com/SnowflakePowered/librashader/archive/refs/tags/librashader-v$VERSION.tar.gz"
    mv "$TGZ.part" "$TGZ"
fi
echo "$SHA256  $TGZ" | sha256sum -c - >/dev/null
[ -d "$SRC" ] || tar -xzf "$TGZ" -C "$DEPS"
command -v cargo >/dev/null || { echo "cargo (Rust) is required" >&2; exit 1; }
CARGO_HOME_DIR="${CARGO_HOME:-$HOME/.cargo}"
RUSTUP_HOME_DIR="${RUSTUP_HOME:-$HOME/.rustup}"
# rustc applies the last matching rule: general first, specific last
export RUSTFLAGS="${RUSTFLAGS:-} --remap-path-prefix=$HOME=/home --remap-path-prefix=$CARGO_HOME_DIR=/cargo --remap-path-prefix=$RUSTUP_HOME_DIR=/rustup --remap-path-prefix=$SRC=/librashader"
(cd "$SRC" && cargo build --quiet --release --locked -p librashader-capi --lib --no-default-features --features runtime-opengl)
cp "$SRC/target/release/liblibrashader_capi.so" "$OUT/librashader.so"
strip --strip-unneeded "$OUT/librashader.so" 2>/dev/null || true
rm -f "$OUT"/version-* && touch "$OUT/version-$STAMP"
echo "$OUT/librashader.so"
