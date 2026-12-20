#include <stdint.h>
#include <stddef.h>
#include <windows.h>

#define SL_RESULT_OK 0
#define SL_RESULT_FEATURE_NOT_SUPPORTED 21
#define SL_API __declspec(dllexport) __cdecl

static uint8_t g_dummy_frame_token[64];

SL_API int slInit(const void *pref, uint64_t sdkVersion) { (void)pref; (void)sdkVersion; return SL_RESULT_OK; }
SL_API int slShutdown(void) { return SL_RESULT_OK; }
SL_API int slIsFeatureSupported(uint32_t feature, const void *adapterInfo) { (void)feature; (void)adapterInfo; return SL_RESULT_FEATURE_NOT_SUPPORTED; }
SL_API int slIsFeatureLoaded(uint32_t feature, int8_t *loaded) { (void)feature; if (loaded) *loaded = 0; return SL_RESULT_OK; }
SL_API int slSetFeatureLoaded(uint32_t feature, int8_t loaded) { (void)feature; (void)loaded; return SL_RESULT_OK; }
SL_API int slGetFeatureRequirements(uint32_t feature, void *req) { (void)feature; (void)req; return SL_RESULT_FEATURE_NOT_SUPPORTED; }
SL_API int slGetFeatureVersion(uint32_t feature, void *ver) { (void)feature; (void)ver; return SL_RESULT_FEATURE_NOT_SUPPORTED; }
SL_API int slGetFeatureFunction(uint32_t feature, const char *name, void **fn) { (void)feature; (void)name; if (fn) *fn = NULL; return SL_RESULT_FEATURE_NOT_SUPPORTED; }
SL_API int slSetD3DDevice(void *dev) { (void)dev; return SL_RESULT_OK; }
SL_API int slSetVulkanInfo(const void *info) { (void)info; return SL_RESULT_OK; }
SL_API int slSetConstants(const void *c, const void *frame, const void *vp) { (void)c; (void)frame; (void)vp; return SL_RESULT_OK; }
SL_API int slSetTag(const void *vp, const void *tags, uint32_t n, void *cmd) { (void)vp; (void)tags; (void)n; (void)cmd; return SL_RESULT_OK; }
SL_API int slSetTagForFrame(const void *frame, const void *vp, const void *tags, uint32_t n, void *cmd) { (void)frame; (void)vp; (void)tags; (void)n; (void)cmd; return SL_RESULT_OK; }
SL_API int slGetNewFrameToken(void **token, const uint32_t *frameIndex) {
    if (frameIndex) *(uint32_t *)g_dummy_frame_token = *frameIndex;
    if (token) *token = g_dummy_frame_token;
    return SL_RESULT_OK;
}
SL_API int slUpgradeInterface(void **baseInterface) { (void)baseInterface; return SL_RESULT_OK; }
SL_API int slGetNativeInterface(void *proxyInterface, void **baseInterface) { if (baseInterface) *baseInterface = proxyInterface; return SL_RESULT_OK; }
SL_API int slAllocateResources(void *cmd, uint32_t feature, const void *vp) { (void)cmd; (void)feature; (void)vp; return SL_RESULT_FEATURE_NOT_SUPPORTED; }
SL_API int slFreeResources(uint32_t feature, const void *vp) { (void)feature; (void)vp; return SL_RESULT_OK; }
SL_API int slEvaluateFeature(uint32_t feature, const void *frame, const void **inputs, uint32_t n, void *cmd) { (void)feature; (void)frame; (void)inputs; (void)n; (void)cmd; return SL_RESULT_FEATURE_NOT_SUPPORTED; }

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID r) { (void)h; (void)reason; (void)r; return TRUE; }
