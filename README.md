# vk3d-vulkan-sarek

Direct3D 12 (Feature Level 12_0 / 12_1) compatibility layer backporting modern `vkd3d-proton` (v3.2.0) onto **Vulkan 1.2** hardware (e.g., NVIDIA Kepler R470, legacy GCN, older Intel GPUs).

## Architecture
1. **`vkd3d-proton` Vulkan 1.2 Compat (`src/vkd3d-proton/`, `patches/0001-*.patch`):**
   - Translates `VK_KHR_dynamic_rendering` (`vkCmdBeginRendering` / `vkCmdEndRendering`) onto a hashed `VkRenderPass` + `VkFramebuffer` cache (`renderpass_compat.c`) with a 1024-entry FNV-1a lookup and bounded 256-slot deferred retirement ring.
   - Provides Vulkan 1.2 fallbacks for `vkGetDeviceBufferMemoryRequirements` / `vkGetDeviceImageMemoryRequirements` and gates Vulkan 1.3 / `maintenance5` / `VK_EXT_mutable_descriptor_type` paths.
   - Guards `d3d12_command_queue_Wait` against `NULL` fence pointers from unsupported NT shared handles.
2. **DXGI ↔ `vkd3d-proton` 3.2.0 Swapchain Bridge (`src/dxvk-sarek/`, `patches/0002-*.patch`):**
   - Bridges `dxvk-sarek` (Vulkan 1.2) `dxgi.dll` to modern `vkd3d-proton`'s `IDXGIVkSwapChainFactory` (`{e7d6c3ca-23a0-4e08-9f2f-ea5231df6633}`).
   - Fixes `ComObject` initial refcount (`ref(new DxgiSwapChain(...))`), syncs `SwapChainFlags` on `ResizeBuffers`, and safely returns `E_NOINTERFACE` on unknown Streamline GUID queries.
3. **Streamline Pass-Through Stub (`src/sl-stub/`):**
   - Clean-room `sl.interposer.dll` stub + `.def` forwarders allowing UE5 `StreamlineCore` titles to initialize cleanly on non-RTX GPUs without hooking DXGI swapchains.

## Verified Milestones (NVIDIA GeForce GTX 660 / R470.256.02 / Vulkan 1.2.175)
- **Conformance (`d3d12.exe`):** 213/213 draw tests passing; 106/106 Shader Model 6.x tests passing.
- **Real-World UE 5.1 (`Palworld`):** Full D3D12 RHI startup, shader PSO caching, `1920x1080` swapchain resize, UI menus, and 3D world rendering.
