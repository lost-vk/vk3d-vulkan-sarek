# Building from Source

Dependencies: `meson`, `ninja`, `glslangValidator`, and `mingw-w64` (`x86_64-w64-mingw32-gcc`, `x86_64-w64-mingw32-g++`).

1. **vkd3d-proton (`d3d12.dll`, `d3d12core.dll`)** — checkout `f5210c14`, `git submodule update --init --recursive`, apply `patches/0001-vkd3d-proton-vulkan12-compat.patch`, build with `meson setup build-x64 --cross-file build-win64.txt --buildtype release && ninja -C build-x64 libs/d3d12/d3d12.dll libs/d3d12core/d3d12core.dll`.
2. **dxvk-sarek (`dxgi.dll`)** — checkout `v1.15`, `git submodule update --init --recursive`, apply `patches/0002-dxvk-sarek-vkd3d-swapchain-bridge.patch`, build with `meson setup build-x64 --cross-file build-win64.txt --buildtype release && ninja -C build-x64 src/dxgi/dxgi.dll`.
3. **Optional `sl.interposer.dll` stub** — `cd src/sl-stub && x86_64-w64-mingw32-gcc -shared -O2 sl_stub.c sl_stub.def -o sl.interposer.dll`.

## Optional Kepler SM 3.0 Build (`0003`)

To build the Kepler `SM 3.0` optimized variant (`kepler-sm30-win64`), apply `patches/0003-vkd3d-proton-kepler-sm30-opt.patch` after `0001-vkd3d-proton-vulkan12-compat.patch` before running `meson setup`.
