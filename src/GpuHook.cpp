// CoGem Pro - OpenFX GPU hook.
// The OpenFX C++ Support library does not hand the host's GPU queue / stream to plug-ins. We therefore sit in front of
// the plug-in's main entry point: in the describe action we tell the host which GPU APIs we can render with, and in the
// render action we remember (per thread) which API the host chose and its stream / command queue. Everything else is
// forwarded untouched to the Support library.
#include <cstdlib>
#include <cstring>
#include "ofxCore.h"
#include "ofxImageEffect.h"
#include "ofxProperty.h"
#if defined(__has_include)
#  if __has_include("ofxGPURender.h")
#    include "ofxGPURender.h"
#  endif
#endif
#include "GpuHook.h"

#ifndef kOfxImageEffectPropOpenCLRenderSupported
#define kOfxImageEffectPropOpenCLRenderSupported "OfxImageEffectPropOpenCLRenderSupported"
#endif
#ifndef kOfxImageEffectPropOpenCLEnabled
#define kOfxImageEffectPropOpenCLEnabled "OfxImageEffectPropOpenCLEnabled"
#endif
#ifndef kOfxImageEffectPropOpenCLCommandQueue
#define kOfxImageEffectPropOpenCLCommandQueue "OfxImageEffectPropOpenCLCommandQueue"
#endif
#ifndef kOfxImageEffectPropCudaRenderSupported
#define kOfxImageEffectPropCudaRenderSupported "OfxImageEffectPropCudaRenderSupported"
#endif
#ifndef kOfxImageEffectPropCudaEnabled
#define kOfxImageEffectPropCudaEnabled "OfxImageEffectPropCudaEnabled"
#endif
#ifndef kOfxImageEffectPropCudaStream
#define kOfxImageEffectPropCudaStream "OfxImageEffectPropCudaStream"
#endif
#ifndef kOfxImageEffectPropMetalRenderSupported
#define kOfxImageEffectPropMetalRenderSupported "OfxImageEffectPropMetalRenderSupported"
#endif
#ifndef kOfxImageEffectPropMetalEnabled
#define kOfxImageEffectPropMetalEnabled "OfxImageEffectPropMetalEnabled"
#endif
#ifndef kOfxImageEffectPropMetalCommandQueue
#define kOfxImageEffectPropMetalCommandQueue "OfxImageEffectPropMetalCommandQueue"
#endif

#ifdef _MSC_VER
#define FILM_TLS __declspec(thread)
#else
#define FILM_TLS __thread
#endif

extern "C" OfxPlugin* SupportOfxGetPlugin(int nth);   // the Support library's OfxGetPlugin, renamed at build time

namespace {
OfxHost* gHost = nullptr;
OfxPropertySuiteV1* gProp = nullptr;
OfxImageEffectSuiteV1* gEffect = nullptr;
OfxPluginEntryPoint* gOrigMain = nullptr;
void (*gOrigSetHost)(OfxHost*) = nullptr;
FILM_TLS int tlsApi = 0;
FILM_TLS void* tlsQueue = nullptr;

bool hostSays(const char* prop) {
    if (!gHost || !gProp || !gHost->host) return false;
    char* s = nullptr;
    return gProp->propGetString(gHost->host, prop, 0, &s) == kOfxStatOK && s && std::strcmp(s, "true") == 0;
}

void hookSetHost(OfxHost* h) {
    gHost = h; gProp = nullptr; gEffect = nullptr;
    if (h && h->fetchSuite) {
        gProp = (OfxPropertySuiteV1*)h->fetchSuite(h->host, kOfxPropertySuite, 1);
        gEffect = (OfxImageEffectSuiteV1*)h->fetchSuite(h->host, kOfxImageEffectSuite, 1);
    }
    if (gOrigSetHost) gOrigSetHost(h);
}

// which API the host enabled for this render (CUDA is preferred, then Metal, then OpenCL)
void readRenderArgs(OfxPropertySetHandle inArgs) {
    struct Cand { const char* enabled; const char* queue; int api; };
    static const Cand cands[] = {
        {kOfxImageEffectPropCudaEnabled, kOfxImageEffectPropCudaStream, (int)film::gpu::HOST_CUDA},
        {kOfxImageEffectPropMetalEnabled, kOfxImageEffectPropMetalCommandQueue, (int)film::gpu::HOST_METAL},
        {kOfxImageEffectPropOpenCLEnabled, kOfxImageEffectPropOpenCLCommandQueue, (int)film::gpu::HOST_OPENCL},
    };
    for (size_t i = 0; i < sizeof(cands) / sizeof(cands[0]); ++i) {
        int en = 0; void* q = nullptr;
        if (gProp->propGetInt(inArgs, cands[i].enabled, 0, &en) == kOfxStatOK && en) {
            gProp->propGetPointer(inArgs, cands[i].queue, 0, &q);   // a CUDA stream may legitimately be null (default stream)
            tlsApi = cands[i].api; tlsQueue = q;
            return;
        }
    }
}

OfxStatus hookMain(const char* action, const void* handle, OfxPropertySetHandle inArgs, OfxPropertySetHandle outArgs) {
    const bool isRender = action && std::strcmp(action, kOfxImageEffectActionRender) == 0;
    const bool isDescribe = action && std::strcmp(action, kOfxActionDescribe) == 0;
    tlsApi = 0; tlsQueue = nullptr;
    if (isRender && gProp && inArgs && !std::getenv("OPENFILM_DISABLE_HOST_GPU")) readRenderArgs(inArgs);
    OfxStatus st = gOrigMain ? gOrigMain(action, handle, inArgs, outArgs) : kOfxStatReplyDefault;
    if (isRender) { tlsApi = 0; tlsQueue = nullptr; }
    if (isDescribe && (st == kOfxStatOK || st == kOfxStatReplyDefault) && gEffect && gProp && !std::getenv("OPENFILM_DISABLE_HOST_GPU")) {
        OfxPropertySetHandle props = nullptr;
        if (gEffect->getPropertySet((OfxImageEffectHandle)handle, &props) == kOfxStatOK && props) {
            // advertise only the APIs this platform can actually run; the host picks the one matching its own GPU mode
#if defined(__APPLE__)
            if (hostSays(kOfxImageEffectPropMetalRenderSupported)) gProp->propSetString(props, kOfxImageEffectPropMetalRenderSupported, 0, "true");
#else
            if (hostSays(kOfxImageEffectPropCudaRenderSupported)) gProp->propSetString(props, kOfxImageEffectPropCudaRenderSupported, 0, "true");
            if (hostSays(kOfxImageEffectPropOpenCLRenderSupported)) gProp->propSetString(props, kOfxImageEffectPropOpenCLRenderSupported, 0, "true");
#endif
        }
    }
    return st;
}
} // namespace

namespace film { namespace gpu {
HostGpu currentHostGpu() {
    HostGpu h;
    h.api = (HostApi)tlsApi; h.queue = tlsQueue;
    return h;
}
}}

extern "C" {
OfxExport OfxPlugin* OfxGetPlugin(int nth) {
    static OfxPlugin copies[16];
    if (nth < 0 || nth >= 16) return nullptr;
    OfxPlugin* p = SupportOfxGetPlugin(nth);
    if (!p) return nullptr;
    copies[nth] = *p;
    gOrigMain = p->mainEntry;
    gOrigSetHost = p->setHost;
    copies[nth].mainEntry = hookMain;
    copies[nth].setHost = hookSetHost;
    return &copies[nth];
}
}
