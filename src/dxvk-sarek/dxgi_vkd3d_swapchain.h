#pragma once
#include <vulkan/vulkan.h>
#include "dxgi_interfaces.h"

MIDL_INTERFACE("1e7895a1-1bc3-4f9c-a670-290a4bc9581a")
IDXGIVkSurfaceFactory : public IUnknown {
  virtual VkResult STDMETHODCALLTYPE CreateSurface(VkInstance, VkPhysicalDevice, VkSurfaceKHR*) = 0;
};

MIDL_INTERFACE("e4a9059e-b569-46ab-8de7-501bd2bc7f7a")
IDXGIVkSwapChainModern : public IUnknown {
  virtual HRESULT STDMETHODCALLTYPE GetDesc(DXGI_SWAP_CHAIN_DESC1*) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetAdapter(REFIID, void**) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetDevice(REFIID, void**) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetImage(UINT, REFIID, void**) = 0;
  virtual UINT STDMETHODCALLTYPE GetImageIndex() = 0;
  virtual UINT STDMETHODCALLTYPE GetFrameLatency() = 0;
  virtual HANDLE STDMETHODCALLTYPE GetFrameLatencyEvent() = 0;
  virtual HRESULT STDMETHODCALLTYPE ChangeProperties(const DXGI_SWAP_CHAIN_DESC1*, const UINT*, IUnknown* const*) = 0;
  virtual HRESULT STDMETHODCALLTYPE SetPresentRegion(const RECT*) = 0;
  virtual HRESULT STDMETHODCALLTYPE SetGammaControl(UINT, const DXGI_RGB*) = 0;
  virtual HRESULT STDMETHODCALLTYPE SetFrameLatency(UINT) = 0;
  virtual HRESULT STDMETHODCALLTYPE Present(UINT, UINT, const DXGI_PRESENT_PARAMETERS*) = 0;
  virtual UINT STDMETHODCALLTYPE CheckColorSpaceSupport(DXGI_COLOR_SPACE_TYPE) = 0;
  virtual HRESULT STDMETHODCALLTYPE SetColorSpace(DXGI_COLOR_SPACE_TYPE) = 0;
  virtual HRESULT STDMETHODCALLTYPE SetHDRMetaData(const void*) = 0;
};

MIDL_INTERFACE("e7d6c3ca-23a0-4e08-9f2f-ea5231df6633")
IDXGIVkSwapChainFactory : public IUnknown {
  virtual HRESULT STDMETHODCALLTYPE CreateSwapChain(IDXGIVkSurfaceFactory*, const DXGI_SWAP_CHAIN_DESC1*, IDXGIVkSwapChainModern**) = 0;
};

__CRT_UUID_DECL(IDXGIVkSurfaceFactory,   0x1e7895a1,0x1bc3,0x4f9c,0xa6,0x70,0x29,0x0a,0x4b,0xc9,0x58,0x1a);
__CRT_UUID_DECL(IDXGIVkSwapChainModern,  0xe4a9059e,0xb569,0x46ab,0x8d,0xe7,0x50,0x1b,0xd2,0xbc,0x7f,0x7a);
__CRT_UUID_DECL(IDXGIVkSwapChainFactory, 0xe7d6c3ca,0x23a0,0x4e08,0x9f,0x2f,0xea,0x52,0x31,0xdf,0x66,0x33);
