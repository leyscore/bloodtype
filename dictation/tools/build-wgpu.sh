#!/bin/bash
# build-wgpu.sh OUT.so: the graphics library of the Linux app, made from its source with only what the app uses, Vulkan and WGSL:
# a third of the size of the one its authors publish, which also holds OpenGL, GLSL and SPIR-V.
# Needs cargo, clang (for its headers), and what tools/setup-linux.sh installs.
set -eo pipefail
out=$(realpath -m "$1"); version=v29.0.1.1
D=$(mktemp -d); trap 'rm -rf "$D"' EXIT; cd "$D"
curl -fsSL "https://github.com/gfx-rs/wgpu-native/archive/refs/tags/$version.tar.gz" -o wgpu.tar.gz
echo "6008651e1d10022d4ded15b69405b4ba88577be5d623938ba98ad241b2cbf818  wgpu.tar.gz" | sha256sum -c --quiet
tar xzf wgpu.tar.gz --strip-components=1
cp /usr/local/include/webgpu/webgpu.h ffi/webgpu-headers/
[ -n "$LIBCLANG_PATH" ] || export LIBCLANG_PATH=$(dirname "$(ls /usr/lib/llvm-*/lib/libclang*.so* | tail -1)")
export CARGO_PROFILE_RELEASE_OPT_LEVEL=s CARGO_PROFILE_RELEASE_LTO=fat CARGO_PROFILE_RELEASE_CODEGEN_UNITS=1 CARGO_PROFILE_RELEASE_PANIC=abort CARGO_PROFILE_RELEASE_STRIP=symbols
RUSTFLAGS="--remap-path-prefix=$HOME=. --remap-path-prefix=$D=." cargo build --release --locked --no-default-features --features wgsl,vulkan
mkdir -p "$(dirname "$out")"; cp target/release/libwgpu_native.so "$out"; ls -l "$out"
