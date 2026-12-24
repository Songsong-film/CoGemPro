// CoGem Pro - a minimal OpenFX host for tests: loads the built plug-in (.ofx) and drives it through the C API, the way an
// application such as Resolve does (describe, create instance, parameter edits, render on CPU frames). Linux / macOS.
//
// What it models: property sets, parameters with values / keyframe counts / enabled / secret flags, and instance-changed
// actions - with reason "user edited" for userSet*() and "plug-in edited" for every value the plug-in itself sets (the
// OpenFX rule). notifyPluginEdits = false is a host that does not report the plug-in's own edits. Hosts differ in details,
// so passing here does not prove the behaviour in a particular application.
#pragma once
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <map>
#include <memory>
#include <string>
#include <vector>
#include <dlfcn.h>
#include "ofxCore.h"
#include "ofxImageEffect.h"
#include "ofxMemory.h"
#include "ofxMessage.h"
#include "ofxMultiThread.h"
#include "ofxParam.h"
#include "ofxProperty.h"

namespace mock {

struct PropVal { void* p = nullptr; std::string s; double d = 0; int i = 0; };
struct Props {
    std::map<std::string, std::vector<PropVal>> m;
    PropVal& at(const char* n, int k) { std::vector<PropVal>& v = m[n]; if ((int)v.size() <= k) v.resize((size_t)k + 1); return v[(size_t)k]; }
    const PropVal* find(const char* n, int k) const { auto it = m.find(n); return it == m.end() || k < 0 || k >= (int)it->second.size() ? nullptr : &it->second[(size_t)k]; }
    void set(const char* n, const std::string& v, int k = 0) { at(n, k).s = v; }
    void set(const char* n, const char* v, int k = 0) { at(n, k).s = v; }
    void set(const char* n, int v, int k = 0) { at(n, k).i = v; }
    void set(const char* n, double v, int k = 0) { at(n, k).d = v; }
    void set(const char* n, void* v, int k = 0) { at(n, k).p = v; }
    int getInt(const char* n, int def) const { const PropVal* v = find(n, 0); return v ? v->i : def; }
};

struct Param {
    std::string name, type; Props props; double d = 0; int i = 0; std::string s; unsigned keys = 0;
    struct Effect* owner = nullptr;
    bool enabled() const { return props.getInt(kOfxParamPropEnabled, 1) != 0; }
    bool secret() const { return props.getInt(kOfxParamPropSecret, 0) != 0; }
};
struct Clip { std::string name; Props props; struct Effect* owner = nullptr; };
struct Effect {
    Props props; std::deque<Param> params; std::map<std::string, Param*> byName; std::map<std::string, std::unique_ptr<Clip>> clips; Props setProps;
    Param* find(const std::string& n) { auto it = byName.find(n); return it == byName.end() ? nullptr : it->second; }
};
struct Frame { std::vector<float> px; int W = 0, H = 0, pad = 0; };   // pad: unused floats at the end of every row

struct Host {
    OfxHost ofx; Props hostProps; OfxPlugin* plugin = nullptr; void* lib = nullptr;
    Effect desc, ctx; std::unique_ptr<Effect> inst;
    Frame src, dst;
    bool notifyPluginEdits = true, creating = false;
    int depth = 0, maxDepth = 0;
    long nGetHandle = 0, nGetValue = 0, nSetValue = 0, nPropSet = 0, nChanged = 0;      // calls made by the plug-in
    void resetCounts() { nGetHandle = nGetValue = nSetValue = nPropSet = nChanged = 0; }
};
inline Host& host() { static Host h; return h; }

#define MOCK_PROPS(h) (reinterpret_cast<Props*>(h))
#define MOCK_EFFECT(h) (reinterpret_cast<Effect*>(h))
#define MOCK_PARAM(h) (reinterpret_cast<Param*>(h))
#define MOCK_CLIP(h) (reinterpret_cast<Clip*>(h))

// ---- property suite. Reading a property that was never set gives 0 / "" (kOfxStatOK).
inline OfxStatus pSetP(OfxPropertySetHandle h, const char* n, int k, void* v) { MOCK_PROPS(h)->at(n, k).p = v; return kOfxStatOK; }
inline OfxStatus pSetS(OfxPropertySetHandle h, const char* n, int k, const char* v) { MOCK_PROPS(h)->at(n, k).s = v ? v : ""; return kOfxStatOK; }
inline OfxStatus pSetD(OfxPropertySetHandle h, const char* n, int k, double v) { MOCK_PROPS(h)->at(n, k).d = v; return kOfxStatOK; }
inline OfxStatus pSetI(OfxPropertySetHandle h, const char* n, int k, int v) { ++host().nPropSet; MOCK_PROPS(h)->at(n, k).i = v; return kOfxStatOK; }
template <class T> OfxStatus pSetN(OfxStatus (*f)(OfxPropertySetHandle, const char*, int, T), OfxPropertySetHandle h, const char* n, int c, const T* v) { for (int k = 0; k < c; ++k) f(h, n, k, v[k]); return kOfxStatOK; }
inline OfxStatus pSetPN(OfxPropertySetHandle h, const char* n, int c, void* const* v) { return pSetN<void*>(pSetP, h, n, c, v); }
inline OfxStatus pSetSN(OfxPropertySetHandle h, const char* n, int c, const char* const* v) { return pSetN<const char*>(pSetS, h, n, c, v); }
inline OfxStatus pSetDN(OfxPropertySetHandle h, const char* n, int c, const double* v) { return pSetN<double>(pSetD, h, n, c, v); }
inline OfxStatus pSetIN(OfxPropertySetHandle h, const char* n, int c, const int* v) { return pSetN<int>(pSetI, h, n, c, v); }
inline OfxStatus pGetP(OfxPropertySetHandle h, const char* n, int k, void** v) { const PropVal* p = MOCK_PROPS(h)->find(n, k); *v = p ? p->p : nullptr; return kOfxStatOK; }
inline OfxStatus pGetS(OfxPropertySetHandle h, const char* n, int k, char** v) { const PropVal* p = MOCK_PROPS(h)->find(n, k); static char empty[1] = {0}; *v = p ? const_cast<char*>(p->s.c_str()) : empty; return kOfxStatOK; }
inline OfxStatus pGetD(OfxPropertySetHandle h, const char* n, int k, double* v) { const PropVal* p = MOCK_PROPS(h)->find(n, k); *v = p ? p->d : 0; return kOfxStatOK; }
inline OfxStatus pGetI(OfxPropertySetHandle h, const char* n, int k, int* v) {
    const PropVal* p = MOCK_PROPS(h)->find(n, k);
    *v = p ? p->i : (!std::strcmp(n, kOfxParamPropEnabled) ? 1 : 0);      // a parameter is enabled unless told otherwise
    return kOfxStatOK;
}
inline OfxStatus pGetPN(OfxPropertySetHandle h, const char* n, int c, void** v) { for (int k = 0; k < c; ++k) pGetP(h, n, k, v + k); return kOfxStatOK; }
inline OfxStatus pGetSN(OfxPropertySetHandle h, const char* n, int c, char** v) { for (int k = 0; k < c; ++k) pGetS(h, n, k, v + k); return kOfxStatOK; }
inline OfxStatus pGetDN(OfxPropertySetHandle h, const char* n, int c, double* v) { for (int k = 0; k < c; ++k) pGetD(h, n, k, v + k); return kOfxStatOK; }
inline OfxStatus pGetIN(OfxPropertySetHandle h, const char* n, int c, int* v) { for (int k = 0; k < c; ++k) pGetI(h, n, k, v + k); return kOfxStatOK; }
inline OfxStatus pReset(OfxPropertySetHandle h, const char* n) { MOCK_PROPS(h)->m.erase(n); return kOfxStatOK; }
inline OfxStatus pDim(OfxPropertySetHandle h, const char* n, int* c) { auto it = MOCK_PROPS(h)->m.find(n); *c = it == MOCK_PROPS(h)->m.end() ? 0 : (int)it->second.size(); return kOfxStatOK; }

// ---- parameters
inline void sendChanged(Effect* e, const std::string& name, const char* reason);
inline OfxStatus prDefine(OfxParamSetHandle h, const char* type, const char* name, OfxPropertySetHandle* out) {
    Effect* e = MOCK_EFFECT(h);
    if (e->find(name)) return kOfxStatErrExists;
    e->params.emplace_back(); Param& p = e->params.back(); p.name = name; p.type = type; e->byName[name] = &p;
    p.props.set(kOfxPropType, kOfxTypeParameter); p.props.set(kOfxPropName, name); p.props.set(kOfxParamPropType, type);
    if (out) *out = (OfxPropertySetHandle)&p.props;
    return kOfxStatOK;
}
inline OfxStatus prHandle(OfxParamSetHandle h, const char* name, OfxParamHandle* out, OfxPropertySetHandle* props) {
    ++host().nGetHandle;
    Param* p = MOCK_EFFECT(h)->find(name); if (!p) return kOfxStatErrUnknown;
    *out = (OfxParamHandle)p; if (props) *props = (OfxPropertySetHandle)&p->props;
    return kOfxStatOK;
}
inline OfxStatus prSetProps(OfxParamSetHandle h, OfxPropertySetHandle* out) { *out = (OfxPropertySetHandle)&MOCK_EFFECT(h)->setProps; return kOfxStatOK; }
inline OfxStatus prProps(OfxParamHandle h, OfxPropertySetHandle* out) { *out = (OfxPropertySetHandle)&MOCK_PARAM(h)->props; return kOfxStatOK; }
inline OfxStatus getV(Param* p, va_list a) {
    ++host().nGetValue;
    if (p->type == kOfxParamTypeDouble) *va_arg(a, double*) = p->d;
    else if (p->type == kOfxParamTypeBoolean || p->type == kOfxParamTypeChoice) *va_arg(a, int*) = p->i;
    else if (p->type == kOfxParamTypeString) *va_arg(a, char**) = const_cast<char*>(p->s.c_str());
    else return kOfxStatErrUnsupported;
    return kOfxStatOK;
}
inline OfxStatus setV(Param* p, va_list a) {
    ++host().nSetValue;
    if (p->type == kOfxParamTypeDouble) p->d = va_arg(a, double);
    else if (p->type == kOfxParamTypeBoolean || p->type == kOfxParamTypeChoice) p->i = va_arg(a, int);
    else if (p->type == kOfxParamTypeString) p->s = va_arg(a, const char*);
    else return kOfxStatErrUnsupported;
    if (host().notifyPluginEdits && !host().creating) sendChanged(p->owner, p->name, kOfxChangePluginEdited);
    return kOfxStatOK;
}
inline OfxStatus prGet(OfxParamHandle h, ...) { va_list a; va_start(a, h); const OfxStatus s = getV(MOCK_PARAM(h), a); va_end(a); return s; }
inline OfxStatus prGetAt(OfxParamHandle h, OfxTime t, ...) { va_list a; va_start(a, t); const OfxStatus s = getV(MOCK_PARAM(h), a); va_end(a); return s; }
inline OfxStatus prNoDeriv(OfxParamHandle, OfxTime, ...) { return kOfxStatErrUnsupported; }
inline OfxStatus prNoInteg(OfxParamHandle, OfxTime, OfxTime, ...) { return kOfxStatErrUnsupported; }
inline OfxStatus prSet(OfxParamHandle h, ...) { va_list a; va_start(a, h); const OfxStatus s = setV(MOCK_PARAM(h), a); va_end(a); return s; }
inline OfxStatus prSetAt(OfxParamHandle h, OfxTime t, ...) { va_list a; va_start(a, t); const OfxStatus s = setV(MOCK_PARAM(h), a); va_end(a); return s; }
inline OfxStatus prNumKeys(OfxParamHandle h, unsigned int* n) { *n = MOCK_PARAM(h)->keys; return kOfxStatOK; }
inline OfxStatus prKeyTime(OfxParamHandle, unsigned int, OfxTime*) { return kOfxStatErrBadIndex; }
inline OfxStatus prKeyIndex(OfxParamHandle, OfxTime, int, int*) { return kOfxStatFailed; }
inline OfxStatus prDelKey(OfxParamHandle, OfxTime) { return kOfxStatErrBadIndex; }
inline OfxStatus prDelKeys(OfxParamHandle h) { MOCK_PARAM(h)->keys = 0; return kOfxStatOK; }
inline OfxStatus prCopy(OfxParamHandle, OfxParamHandle, OfxTime, const OfxRangeD*) { return kOfxStatErrUnsupported; }
inline OfxStatus prEditBegin(OfxParamSetHandle, const char*) { return kOfxStatOK; }
inline OfxStatus prEditEnd(OfxParamSetHandle) { return kOfxStatOK; }

// ---- image effect, clips, images
inline OfxStatus eProps(OfxImageEffectHandle h, OfxPropertySetHandle* out) { *out = (OfxPropertySetHandle)&MOCK_EFFECT(h)->props; return kOfxStatOK; }
inline OfxStatus eParamSet(OfxImageEffectHandle h, OfxParamSetHandle* out) { *out = (OfxParamSetHandle)h; return kOfxStatOK; }
inline OfxStatus cDefine(OfxImageEffectHandle h, const char* n, OfxPropertySetHandle* out) {
    std::unique_ptr<Clip>& c = MOCK_EFFECT(h)->clips[n]; c.reset(new Clip); c->name = n; c->owner = MOCK_EFFECT(h);
    c->props.set(kOfxPropType, kOfxTypeClip); c->props.set(kOfxPropName, n);
    if (out) *out = (OfxPropertySetHandle)&c->props;
    return kOfxStatOK;
}
inline OfxStatus cHandle(OfxImageEffectHandle h, const char* n, OfxImageClipHandle* out, OfxPropertySetHandle* props) {
    auto it = MOCK_EFFECT(h)->clips.find(n); if (it == MOCK_EFFECT(h)->clips.end()) return kOfxStatErrUnknown;
    *out = (OfxImageClipHandle)it->second.get(); if (props) *props = (OfxPropertySetHandle)&it->second->props;
    return kOfxStatOK;
}
inline OfxStatus cProps(OfxImageClipHandle h, OfxPropertySetHandle* out) { *out = (OfxPropertySetHandle)&MOCK_CLIP(h)->props; return kOfxStatOK; }
inline OfxStatus cImage(OfxImageClipHandle h, OfxTime, const OfxRectD*, OfxPropertySetHandle* out) {
    Frame& f = MOCK_CLIP(h)->name == kOfxImageEffectOutputClipName ? host().dst : host().src;
    Props* p = new Props;
    p->set(kOfxPropType, kOfxTypeImage); p->set(kOfxImageEffectPropPixelDepth, kOfxBitDepthFloat); p->set(kOfxImageEffectPropComponents, kOfxImageComponentRGBA);
    p->set(kOfxImageEffectPropPreMultiplication, kOfxImageOpaque); p->set(kOfxImagePropField, kOfxImageFieldNone); p->set(kOfxImagePropUniqueIdentifier, "frame");
    p->set(kOfxImageEffectPropRenderScale, 1.0, 0); p->set(kOfxImageEffectPropRenderScale, 1.0, 1); p->set(kOfxImagePropPixelAspectRatio, 1.0);
    p->set(kOfxImagePropData, (void*)f.px.data()); p->set(kOfxImagePropRowBytes, (f.W * 4 + f.pad) * 4);
    const int r[4] = {0, 0, f.W, f.H};
    for (int k = 0; k < 4; ++k) { p->set(kOfxImagePropBounds, r[k], k); p->set(kOfxImagePropRegionOfDefinition, r[k], k); }
    *out = (OfxPropertySetHandle)p;
    return kOfxStatOK;
}
inline OfxStatus cRelease(OfxPropertySetHandle h) { delete MOCK_PROPS(h); return kOfxStatOK; }
inline OfxStatus cRod(OfxImageClipHandle, OfxTime, OfxRectD* r) { r->x1 = r->y1 = 0; r->x2 = host().src.W; r->y2 = host().src.H; return kOfxStatOK; }
inline int eAbort(OfxImageEffectHandle) { return 0; }
inline OfxStatus mAllocI(OfxImageEffectHandle, size_t, OfxImageMemoryHandle*) { return kOfxStatErrUnsupported; }
inline OfxStatus mFreeI(OfxImageMemoryHandle) { return kOfxStatErrUnsupported; }
inline OfxStatus mLockI(OfxImageMemoryHandle, void**) { return kOfxStatErrUnsupported; }

// ---- memory, threads, messages
inline OfxStatus mAlloc(void*, size_t n, void** p) { *p = std::malloc(n); return *p ? kOfxStatOK : kOfxStatErrMemory; }
inline OfxStatus mFree(void* p) { std::free(p); return kOfxStatOK; }
inline OfxStatus tRun(OfxThreadFunctionV1 f, unsigned int, void* a) { f(0, 1, a); return kOfxStatOK; }
inline OfxStatus tCpus(unsigned int* n) { *n = 1; return kOfxStatOK; }
inline OfxStatus tIndex(unsigned int* n) { *n = 0; return kOfxStatOK; }
inline int tSpawned() { return 0; }
inline OfxStatus xMake(OfxMutexHandle* m, int) { *m = (OfxMutexHandle)std::malloc(1); return kOfxStatOK; }
inline OfxStatus xFree(const OfxMutexHandle m) { std::free((void*)m); return kOfxStatOK; }
inline OfxStatus xOne(const OfxMutexHandle) { return kOfxStatOK; }
inline OfxStatus msg(void*, const char*, const char*, const char* f, ...) { std::fprintf(stderr, "plug-in message: %s\n", f ? f : ""); return kOfxStatOK; }

inline const void* fetchSuite(OfxPropertySetHandle, const char* n, int v) {
    static OfxPropertySuiteV1 ps; static OfxParameterSuiteV1 rs; static OfxImageEffectSuiteV1 es; static OfxMemorySuiteV1 ms; static OfxMultiThreadSuiteV1 ts; static OfxMessageSuiteV1 gs;
    ps.propSetPointer = pSetP; ps.propSetString = pSetS; ps.propSetDouble = pSetD; ps.propSetInt = pSetI;
    ps.propSetPointerN = pSetPN; ps.propSetStringN = pSetSN; ps.propSetDoubleN = pSetDN; ps.propSetIntN = pSetIN;
    ps.propGetPointer = pGetP; ps.propGetString = pGetS; ps.propGetDouble = pGetD; ps.propGetInt = pGetI;
    ps.propGetPointerN = pGetPN; ps.propGetStringN = pGetSN; ps.propGetDoubleN = pGetDN; ps.propGetIntN = pGetIN; ps.propReset = pReset; ps.propGetDimension = pDim;
    rs.paramDefine = prDefine; rs.paramGetHandle = prHandle; rs.paramSetGetPropertySet = prSetProps; rs.paramGetPropertySet = prProps;
    rs.paramGetValue = prGet; rs.paramGetValueAtTime = prGetAt; rs.paramGetDerivative = prNoDeriv; rs.paramGetIntegral = prNoInteg;
    rs.paramSetValue = prSet; rs.paramSetValueAtTime = prSetAt; rs.paramGetNumKeys = prNumKeys; rs.paramGetKeyTime = prKeyTime; rs.paramGetKeyIndex = prKeyIndex;
    rs.paramDeleteKey = prDelKey; rs.paramDeleteAllKeys = prDelKeys; rs.paramCopy = prCopy; rs.paramEditBegin = prEditBegin; rs.paramEditEnd = prEditEnd;
    es.getPropertySet = eProps; es.getParamSet = eParamSet; es.clipDefine = cDefine; es.clipGetHandle = cHandle; es.clipGetPropertySet = cProps;
    es.clipGetImage = cImage; es.clipReleaseImage = cRelease; es.clipGetRegionOfDefinition = cRod; es.abort = eAbort;
    es.imageMemoryAlloc = mAllocI; es.imageMemoryFree = mFreeI; es.imageMemoryLock = mLockI; es.imageMemoryUnlock = mFreeI;
    ms.memoryAlloc = mAlloc; ms.memoryFree = mFree;
    ts.multiThread = tRun; ts.multiThreadNumCPUs = tCpus; ts.multiThreadIndex = tIndex; ts.multiThreadIsSpawnedThread = tSpawned;
    ts.mutexCreate = xMake; ts.mutexDestroy = xFree; ts.mutexLock = xOne; ts.mutexUnLock = xOne; ts.mutexTryLock = xOne;
    gs.message = msg;
    if (v != 1) return nullptr;
    if (!std::strcmp(n, kOfxPropertySuite)) return &ps;
    if (!std::strcmp(n, kOfxParameterSuite)) return &rs;
    if (!std::strcmp(n, kOfxImageEffectSuite)) return &es;
    if (!std::strcmp(n, kOfxMemorySuite)) return &ms;
    if (!std::strcmp(n, kOfxMultiThreadSuite)) return &ts;
    if (!std::strcmp(n, kOfxMessageSuite)) return &gs;
    return nullptr;
}

// ---- driving the plug-in
inline bool okStat(OfxStatus s) { return s == kOfxStatOK || s == kOfxStatReplyDefault; }
inline OfxStatus call(const char* action, Effect* e, Props* in = nullptr, Props* out = nullptr) {
    return host().plugin->mainEntry(action, e, (OfxPropertySetHandle)in, (OfxPropertySetHandle)out);
}
inline void sendChanged(Effect* e, const std::string& name, const char* reason) {
    Host& h = host(); ++h.nChanged;
    if (++h.depth > h.maxDepth) h.maxDepth = h.depth;
    if (h.depth > 20) { std::printf("endless instance-changed recursion on %s\n", name.c_str()); std::exit(1); }
    Props in; in.set(kOfxPropType, kOfxTypeParameter); in.set(kOfxPropName, name); in.set(kOfxPropChangeReason, reason); in.set(kOfxPropTime, 0.0);
    in.set(kOfxImageEffectPropRenderScale, 1.0, 0); in.set(kOfxImageEffectPropRenderScale, 1.0, 1);
    const OfxStatus s = call(kOfxActionInstanceChanged, e, &in);
    if (!okStat(s)) { std::printf("instance changed (%s) failed: status %d\n", name.c_str(), s); std::exit(1); }
    --h.depth;
}
inline bool load(const char* path) {
    Host& h = host();
    h.lib = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    if (!h.lib) { std::printf("cannot load %s: %s\n", path, dlerror()); return false; }
    typedef int (*NumFn)(); typedef OfxPlugin* (*GetFn)(int);
    NumFn num = (NumFn)dlsym(h.lib, "OfxGetNumberOfPlugins"); GetFn get = (GetFn)dlsym(h.lib, "OfxGetPlugin");
    if (!num || !get || num() != 1 || !(h.plugin = get(0))) { std::printf("the plug-in entry points are missing\n"); return false; }
    Props& p = h.hostProps;
    p.set(kOfxPropType, kOfxTypeImageEffectHost); p.set(kOfxPropName, "mock"); p.set(kOfxPropLabel, "mock"); p.set(kOfxPropAPIVersion, 1, 0); p.set(kOfxPropAPIVersion, 4, 1);
    p.set(kOfxImageEffectPropSupportedContexts, kOfxImageEffectContextFilter); p.set(kOfxImageEffectPropSupportedComponents, kOfxImageComponentRGBA);
    p.set(kOfxImageEffectPropSupportedPixelDepths, kOfxBitDepthFloat); p.set(kOfxImageEffectPropSupportsMultiResolution, 1);
    p.set(kOfxParamHostPropMaxParameters, -1); p.set(kOfxParamHostPropMaxPages, 0);
    h.ofx.host = (OfxPropertySetHandle)&p; h.ofx.fetchSuite = fetchSuite;
    h.plugin->setHost(&h.ofx);
    if (!okStat(call(kOfxActionLoad, nullptr)) || !okStat(call(kOfxActionDescribe, &h.desc))) { std::printf("load / describe failed\n"); return false; }
    Props in; in.set(kOfxImageEffectPropContext, kOfxImageEffectContextFilter);
    if (!okStat(call(kOfxImageEffectActionDescribeInContext, &h.ctx, &in))) { std::printf("describe in context failed\n"); return false; }
    return true;
}
inline void destroy() { Host& h = host(); if (h.inst) { call(kOfxActionDestroyInstance, h.inst.get()); h.inst.reset(); } }
// a new instance: every parameter at its default, then the saved values (name, number), as when a project is opened
inline bool create(const std::vector<std::pair<std::string, double>>& saved = {}, const std::vector<std::string>& keyed = {}) {
    Host& h = host(); destroy();
    h.inst.reset(new Effect); Effect& e = *h.inst;
    e.props.set(kOfxPropType, kOfxTypeImageEffectInstance); e.props.set(kOfxImageEffectPropContext, kOfxImageEffectContextFilter);
    for (Param& p : h.ctx.params) {
        e.params.push_back(p); Param& q = e.params.back(); q.owner = &e; e.byName[q.name] = &q;
        const PropVal* d = q.props.find(kOfxParamPropDefault, 0);
        if (d) { q.d = d->d; q.i = d->i; q.s = d->s; }
    }
    for (auto& c : h.ctx.clips) {
        std::unique_ptr<Clip>& n = e.clips[c.first]; n.reset(new Clip(*c.second)); n->owner = &e; Props& p = n->props;
        p.set(kOfxImageClipPropConnected, 1); p.set(kOfxImageEffectPropPixelDepth, kOfxBitDepthFloat); p.set(kOfxImageEffectPropComponents, kOfxImageComponentRGBA);
        p.set(kOfxImageEffectPropFrameRange, 0.0, 0); p.set(kOfxImageEffectPropFrameRange, 100.0, 1); p.set(kOfxImageEffectPropFrameRate, 24.0); p.set(kOfxImagePropPixelAspectRatio, 1.0);
    }
    for (const auto& s : saved) { Param* p = e.find(s.first); if (!p) { std::printf("no parameter %s\n", s.first.c_str()); return false; } p->d = s.second; p->i = (int)s.second; }
    for (const std::string& k : keyed) e.find(k)->keys = 2;
    h.creating = true;
    const OfxStatus st = call(kOfxActionCreateInstance, &e);
    h.creating = false;
    return okStat(st);
}
inline Param& param(const std::string& n) { Param* p = host().inst->find(n); if (!p) { std::printf("no parameter %s\n", n.c_str()); std::exit(1); } return *p; }
inline double value(const std::string& n) { Param& p = param(n); return p.type == kOfxParamTypeDouble ? p.d : p.i; }
inline void setRaw(const std::string& n, double v) { Param& p = param(n); p.d = v; p.i = (int)v; }        // no notification
inline void userSet(const std::string& n, double v) { setRaw(n, v); sendChanged(host().inst.get(), n, kOfxChangeUserEdited); }
inline void userPush(const std::string& n) { sendChanged(host().inst.get(), n, kOfxChangeUserEdited); }
inline bool render(double time, int W, int H) {
    Props in, out; in.set(kOfxPropTime, time); in.set(kOfxImageEffectPropFieldToRender, kOfxImageFieldNone); in.set(kOfxImageEffectPropRenderScale, 1.0, 0); in.set(kOfxImageEffectPropRenderScale, 1.0, 1);
    const int r[4] = {0, 0, W, H}; for (int k = 0; k < 4; ++k) in.set(kOfxImageEffectPropRenderWindow, r[k], k);
    return okStat(call(kOfxImageEffectActionRender, host().inst.get(), &in, &out));
}
inline void unload() { destroy(); call(kOfxActionUnload, nullptr); }

} // namespace mock
