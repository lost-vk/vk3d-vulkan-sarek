# vk3d-vulkan-sarek

**Latest Release: v0.1.1**

DirectX 12 (up to Feature Level 12_0) over Vulkan 1.2 — primary target: NVIDIA Kepler GPUs.

Upstream vkd3d-proton (v3.x) requires Vulkan 1.3 (`VK_KHR_dynamic_rendering`) and newer descriptor/swapchain extensions, leaving older Vulkan 1.2 hardware stuck on legacy translation builds that fail to boot modern DX12 games.

`vk3d-vulkan-sarek` backports modern vkd3d-proton onto Vulkan 1.2 and bridges it to `dxvk-sarek`'s `dxgi.dll`. At startup, it probes the GPU's exposed Vulkan extensions, keeping fast native paths where supported (such as `VK_KHR_synchronization2` and `VK_EXT_extended_dynamic_state` 1/2 on R470 Kepler) while falling back cleanly where Vulkan 1.3 features are absent.

> **Maintenance Notice:** I will not be able to actively maintain or update this repository for some time. Both the generic Vulkan 1.2 build and the experimental Kepler SM 3.0 build are preserved as-is.

Early Preview (v0.1.1) — Tested only on an NVIDIA GeForce GTX 660 (Kepler, R470.256.02, Vulkan 1.2.175). Other Vulkan 1.2 GPUs are untested.

## Primary Target & Hardware Scope

- **Primary target:** NVIDIA Kepler (GTX 600 / 700 series on R470 drivers, Vulkan 1.2.175).
- **Other Vulkan 1.2 GPUs:** Untested. GPUs exposing Vulkan 1.2 descriptor indexing, timeline semaphores, buffer device address, `VK_KHR_synchronization2`, and `VK_EXT_extended_dynamic_state` (1 & 2) should work.
- **Feature level:** DirectX 12 up to Feature Level 12_0 (`ROVsSupported` and `ConservativeRasterizationTier` stay disabled unless hardware supports them).

## What Changed

- **Dynamic Rendering -> Vulkan 1.2 RenderPass & Framebuffer Cache (`renderpass_compat.c`):** Translates `vkCmdBeginRendering` / `vkCmdEndRendering` into classic `VkRenderPass` and `VkFramebuffer` objects using a 2048-entry FNV-1a hashed cache (>99.4% hit rate, 0 evictions in Palworld and RE8).
- **2 GB VRAM Headroom Guard (`memory.c`):** Reserves 1/8 of device-local VRAM (256 MiB on a 2 GB card) for non-spillable swapchains and render targets, routing overflow textures/buffers to `HOST_VISIBLE` system memory.
- **DXGI <-> Modern vkd3d-proton Swapchain Bridge (`patches/0002-*.patch`):** Exposes `IDXGIVkSwapChainFactory` in dxvk-sarek v1.15 `dxgi.dll`, fixes `DxgiSwapChain` initial COM refcounting, and syncs `SwapChainFlags` on `ResizeBuffers`.
- **Capability Probes & Stability Fixes (`device.c`, `command.c`, `state.c`):** Startup extension probe log, Vulkan 1.1 `subgroupSize` fallback, NULL fence guard in `d3d12_command_queue_Wait`, and conservative rasterization FIXME.
- **Experimental Kepler (SM 3.0 / R470) Optimization Patch (`patches/0003-vkd3d-proton-kepler-sm30-opt.patch`):** Pure FP32 promotion (`FORCE_MIN16_AS_32BIT` + stripped `RelaxedPrecision`), 63-register spill protection (`FORCE_LOOP`), `SampleGrad` -> `SampleBias` + `+0.5f` `mipLodBias` + 4x anisotropy clamping, and 2 GB Hot-Core VRAM tiering (0 spills).

## Test Results

Hardware: Intel Core i5-2400, NVIDIA GeForce GTX 660 (2 GB), Driver 470.256.02, Vulkan 1.2.175:

| Title | Engine | Resolution & Settings | Result | Known Issues |
| :--- | :--- | :--- | :--- | :--- |
| **Palworld** | UE 5.1.1 (D3D12) | 1080p, Low + Medium Shadows | Renders 3D world, menus, and PSO caching correctly | Needs optional `sl.interposer.dll` stub (`src/sl-stub/`) to bypass Streamline init |
| **Resident Evil Village** | RE Engine (D3D12) | 1080p / 540p, FSR 1 Performance (`ImageQualityRate=1.0`), Low Textures | 15–20 FPS (1080p) / 22 FPS (540p, GPU 100%) open village; 30+ FPS indoors (0 VRAM spills) | Hits GK106 PolyMorph geometry limit in open village; menu quit holds X11 cursor grab (`Alt+F4` exits cleanly) |
| **d3d12.exe tests** | vkd3d conformance | Draw & SM6 subsets | 213/213 draw; 106/106 SM6 pass | Run with `VKD3D_FEATURE_LEVEL=12_0` |

## Install into a Proton Runner

1. Duplicate an existing Proton runner folder inside `~/.steam/root/compatibilitytools.d/` and edit `compatibilitytool.vdf`.
2. Download `vk3d-vulkan-sarek-v0.1.1-generic-win64.tar.gz` or `vk3d-vulkan-sarek-v0.1.1-kepler-sm30-win64.tar.gz`, extract it, and run `./scripts/install-to-proton.sh ~/.steam/root/compatibilitytools.d/Your-Proton-Folder`.
3. Select that runner in Steam (`Properties -> Compatibility`). See [BUILDING.md](BUILDING.md) to compile from source.

## Optional Streamline Stub (`optional-sl-stub/sl.interposer.dll`)

Back up the game's original `sl.interposer.dll` (under `Game/Binaries/Win64/`) and replace it with `optional-sl-stub/sl.interposer.dll` (offline use only).

## Notes & Licenses

- Do not report bugs from this fork to upstream `vkd3d-proton` or DXVK / `dxvk-sarek`. Provided as-is.
- **AI-assisted development:** Large portions of the code, debugging, and documentation were written with AI assistance and verified on real Kepler hardware.
- Licenses: `vkd3d-proton` changes & `renderpass_compat.c` (LGPL-2.1+), `dxvk-sarek` bridge (zlib/libpng), `src/sl-stub/` (MIT).
