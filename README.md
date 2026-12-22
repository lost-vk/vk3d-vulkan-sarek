# vk3d-vulkan-sarek

**Latest Release:** [`v0.1.1`](https://github.com/lost-vk/vk3d-vulkan-sarek/releases)



**DirectX 12 (up to Feature Level 12_0) over Vulkan 1.2 — primary target: NVIDIA Kepler GPUs.**

Upstream `vkd3d-proton` (v3.x) requires Vulkan 1.3 (`VK_KHR_dynamic_rendering`) and newer descriptor/swapchain extensions, leaving older Vulkan 1.2 hardware stuck on legacy translation builds that fail to boot modern DX12 games.

`vk3d-vulkan-sarek` backports modern `vkd3d-proton` onto Vulkan 1.2 and bridges it to `dxvk-sarek`'s `dxgi.dll`. At startup, it probes the GPU's exposed Vulkan extensions, keeping fast native paths where supported (such as `VK_KHR_synchronization2` and `VK_EXT_extended_dynamic_state` 1/2 on R470 Kepler) while falling back cleanly where Vulkan 1.3 features are absent.

> **Maintenance Notice:** I will not be able to actively maintain or update this repository for some time. Both the generic Vulkan 1.2 build and the experimental Kepler `SM 3.0` build are preserved as-is.
>
> **Early Preview (`v0.1.1`)** — Tested only on an NVIDIA GeForce GTX 660 (Kepler, R470.256.02, Vulkan 1.2.175). Other Vulkan 1.2 GPUs are untested.

## Primary Target & Hardware Scope

- **Primary target:** NVIDIA Kepler (`GTX 600` / `700` series on `R470` drivers, Vulkan `1.2.175`).
- **Other Vulkan 1.2 GPUs:** Untested. GPUs exposing Vulkan 1.2 descriptor indexing, timeline semaphores, buffer device address, `VK_KHR_synchronization2`, and `VK_EXT_extended_dynamic_state` (1 & 2) should work, while strict baseline Vulkan 1.2 drivers lacking `sync2` or `extended_dynamic_state` are not yet supported.
- **Feature level:** DirectX 12 up to **Feature Level `12_0`** (`ROVsSupported` and `ConservativeRasterizationTier` stay disabled unless hardware supports them).

## What Changed

1. **Dynamic Rendering -> Vulkan 1.2 RenderPass & Framebuffer Cache (`renderpass_compat.c`)**: Translates `vkCmdBeginRendering` / `vkCmdEndRendering` into classic `VkRenderPass` and `VkFramebuffer` objects using a 2048-entry FNV-1a hashed cache (>99.4% hit rate, 0 evictions in *Palworld* and *RE8*).
2. **2 GB VRAM Headroom Guard (`memory.c`)**: Tracks live per-memory-type allocations and reserves 1/8 of device-local VRAM (`256 MiB` on a 2 GB card) for non-spillable swapchains and render targets, routing overflow textures/buffers to `HOST_VISIBLE` system memory.
3. **DXGI <-> Modern `vkd3d-proton` Swapchain Bridge (`patches/0002-*.patch`)**: Exposes `IDXGIVkSwapChainFactory` (`{e7d6c3ca-23a0-4e08-9f2f-ea5231df6633}`) in `dxvk-sarek` v1.15 `dxgi.dll`, fixes `DxgiSwapChain` initial COM refcounting, and syncs `SwapChainFlags` on `ResizeBuffers`.
4. **Capability Probes & Stability Fixes (`device.c`, `command.c`, `state.c`)**: Startup extension probe log (`vk3d-vulkan-sarek probe: ...`), Vulkan 1.1 `subgroupSize` fallback for wave lane counts, `NULL` fence guard in `d3d12_command_queue_Wait`, and a diagnostic `FIXME` if a PSO requests conservative rasterization.


5. **Experimental Kepler (`SM 3.0` / R470) Optimization Patch (`patches/0003-vkd3d-proton-kepler-sm30-opt.patch`)**: Optional separate patch auto-detecting `0x10de` pre-500 drivers (`g_vkd3d_kepler_opt`) to enable Pure `FP32` promotion (`FORCE_MIN16_AS_32BIT` + stripped `RelaxedPrecision` avoiding tripled `F2F` wrappers), 63-register spill protection (`FORCE_LOOP`), `SampleGrad -> SampleBias` + `+0.5f` linear `mipLodBias` + `4x` anisotropy clamping, and 2 GB Hot-Core VRAM tiering locking RT/DSV/UAVs inside `GK106`'s fast `1,536 MB` (`128-bit`) segment (`0` spills).

## Test Results

Hardware: **Intel Core i5-2400**, **NVIDIA GeForce GTX 660 (2 GB)**, **Driver 470.256.02**, **Vulkan 1.2.175**:

| Title | Engine | Resolution & Settings | Result | Known Issues |
| :--- | :--- | :--- | :--- | :--- |
| **Palworld** | UE 5.1.1 (D3D12) | 1080p, Low + Medium Shadows | Renders 3D world, menus, and PSO caching correctly | Needs optional `sl.interposer.dll` stub (`src/sl-stub/`) to bypass Streamline init |
| **Resident Evil Village** | RE Engine (D3D12) | `1080p` / `540p`, `FSR 1 Performance` (`ImageQualityRate=1.0`), Low Textures | **15–20 FPS** (`1080p`) / **22 FPS** (`540p`, `GPU 100%`) open village; **30+ FPS** indoors (`0` VRAM spills with `0003` Kepler patch) | Hits `GK106` PolyMorph geometry limit in open village; menu quit holds X11 cursor grab (`Alt+F4` exits cleanly) |
| **`d3d12.exe` tests** | vkd3d conformance | Draw & SM6 subsets | 213/213 draw; 106/106 SM6 pass | Run with `VKD3D_FEATURE_LEVEL=12_0` |

## Install into a Proton Runner

1. Duplicate an existing Proton runner folder (e.g., `Proton-CachyOS` or `Proton Experimental`) inside `~/.steam/root/compatibilitytools.d/` and edit `compatibilitytool.vdf` so Steam lists it separately.
2. Download either **`vk3d-vulkan-sarek-v0.1.1-generic-win64.tar.gz`** (`patches/0001` + `0002`, base Vulkan 1.2 + R470 compat) or **`vk3d-vulkan-sarek-v0.1.1-kepler-sm30-win64.tar.gz`** (adds `patches/0003-vkd3d-proton-kepler-sm30-opt.patch`), extract it, and run `./scripts/install-to-proton.sh ~/.steam/root/compatibilitytools.d/Your-Proton-Folder`.
3. Select that runner in Steam (**Properties -> Compatibility**). See [`BUILDING.md`](BUILDING.md) to compile from source.

## Optional Streamline Stub (`optional-sl-stub/sl.interposer.dll`)

A pre-compiled, clean-room MIT-licensed `sl.interposer.dll` pass-through stub is included in `optional-sl-stub/` inside the release archive (source in `src/sl-stub/`). Some UE5 games (such as *Palworld*) ship their own NVIDIA `sl.interposer.dll` in the game folder and fail to initialize on non-RTX GPUs.

- **How to use:** Back up the game's original `sl.interposer.dll` (usually under `Game/Binaries/Win64/`) and replace it with `optional-sl-stub/sl.interposer.dll`.
- **Offline use only:** No proprietary NVIDIA binaries are included, and replacing game files can trigger anti-cheat or file integrity checks—use strictly for offline play.

## Notes & Bug Reports

- **Do not report bugs from this fork to upstream `vkd3d-proton` or `DXVK` / `dxvk-sarek`.**
- Provided as-is with no support guarantees. Not affiliated with Valve, NVIDIA, Capcom, or Pocketpair.
- **AI-assisted development:** Large portions of the compatibility layer code, debugging, and documentation were written with AI assistance and tested/verified on real Kepler hardware.
- When reporting issues here, attach `vulkaninfo --summary` and grouped logs (`VKD3D_DEBUG=warn VKD3D_CONFIG=log_memory_budget PROTON_LOG=1 %command%`).

## Licenses

- **`vkd3d-proton` changes & `renderpass_compat.c`:** LGPL-2.1+ ([`LICENSE`](LICENSE), [`COPYING`](COPYING))
- **`dxvk-sarek` swapchain bridge:** zlib/libpng ([`LICENSES/LICENSE.DXVK-ZLIB`](LICENSES/LICENSE.DXVK-ZLIB))
- **`src/sl-stub/`:** MIT ([`LICENSES/LICENSE.MIT-SL-STUB`](LICENSES/LICENSE.MIT-SL-STUB))
