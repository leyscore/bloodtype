#!/bin/sh
# Installs what building on Ubuntu needs: Blood 0.0.23, Clang 19, wgpu-native v29.
set -eu
blood=0.0.23
wgpu=v29.0.1.1
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
if [ ! -x "$HOME/.blood/bin/blood" ]; then
  curl -fsSL "https://raw.githubusercontent.com/anomalyco/blood/v$blood/tools/install/install.sh" -o "$work/install.sh"
  sh "$work/install.sh" --version "$blood"
fi
apt-get update -qq
apt-get install -y -qq clang-19 libwayland-dev libxcb1-dev libxcb-randr0-dev libxkbcommon-dev libharfbuzz-dev \
  libfontconfig-dev libfreetype-dev libdbus-1-dev mesa-vulkan-drivers xvfb xdotool imagemagick fonts-inter unzip
if [ ! -e /usr/local/lib/libwgpu_native.so ]; then
  curl -fsSL "https://github.com/gfx-rs/wgpu-native/releases/download/$wgpu/wgpu-linux-x86_64-release.zip" -o "$work/wgpu.zip"
  unzip -q "$work/wgpu.zip" -d "$work/wgpu"
  cp "$work/wgpu/lib/libwgpu_native.so" /usr/local/lib/
  cp -r "$work/wgpu/include/webgpu" /usr/local/include/
  ldconfig
fi
(cd "$(dirname "$0")/.." && "$HOME/.blood/bin/blood" pkg fetch)
