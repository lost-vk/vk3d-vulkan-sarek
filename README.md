# vk3d-vulkan-sarek

**DirectX 12 (Feature Level 12_0) translation layer targeting Vulkan 1.2 GPUs** — built for NVIDIA Kepler (`GK106` / `SM 3.0`, R470 legacy drivers) and other Vulkan 1.2 hardware lacking Vulkan 1.3 dynamic rendering and full descriptor indexing.

## Key Features

- **Vulkan 1.2 Compatibility Layer (`patches/0001-vkd3d-proton-vulkan12-compat.patch`):** Emulates missing Vulkan 1.3 dynamic rendering (`VK_KHR_dynamic_rendering` -> `VkRenderPass`/`VkFramebuffer` cache) and dynamic state on Vulkan 1.2 drivers.
- **DXVK-Sarek Swapchain Bridge (`patches/0002-dxvk-sarek-vkd3d-swapchain-bridge.patch`):** Connects `vkd3d-proton` (`d3d12.dll`, `d3d12core.dll`) with `dxvk-sarek` (`dxgi.dll`) for Wine/Proton presentation.
- **Kepler SM 3.0 Optimization Profile (`patches/0003-vkd3d-proton-kepler-sm30-opt.patch`):** Eliminates FP16 `F2F` conversion overhead (`FORCE_MIN16_AS_32BIT`), enforces loop `DontUnroll` (`FORCE_LOOP`) for GK106's 63-register ceiling, and tunes 32-thread warp scheduling.
- **Streamline Interposer Stub (`src/sl-stub/`):** Lightweight `sl.interposer.dll` stub so games shipping NVIDIA Streamline initialize cleanly without DLSS/Reflex hardware crashes.

## Quick Build

See [BUILDING.md](BUILDING.md) for `meson` + `mingw-w64` cross-compilation steps for `d3d12.dll`, `d3d12core.dll`, `dxgi.dll`, and `sl.interposer.dll`.
