#!/usr/bin/env bash
set -euo pipefail
[ $# -lt 1 ] && echo "Usage: $0 /path/to/Proton-Runner" && exit 1
RUNNER="$1"
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cp -fv "$ROOT_DIR/bin-x64/d3d12.dll" "$RUNNER/files/lib/wine/vkd3d-proton/x86_64-windows/d3d12.dll"
cp -fv "$ROOT_DIR/bin-x64/d3d12core.dll" "$RUNNER/files/lib/wine/vkd3d-proton/x86_64-windows/d3d12core.dll"
cp -fv "$ROOT_DIR/bin-x64/dxgi.dll" "$RUNNER/files/lib/wine/dxvk/x86_64-windows/dxgi.dll"
echo "Installed vk3d-vulkan-sarek DLLs into $RUNNER"
