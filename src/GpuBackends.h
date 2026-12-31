// CoGem Pro - GPU backend selection and the two ways of running on it:
//   renderOwn()  : own device, CPU buffers are copied to / from it            (CUDA -> OpenCL on Windows/Linux, Metal -> OpenCL on macOS)
//   renderHost() : the host's (Resolve's) CUDA / OpenCL / Metal frames are used in place, no copies (zero-copy)
// Every backend must pass a small self-test against the CPU engine before it is used; anything that fails or throws an
// error falls back (host buffers -> CPU round trip, own device -> CPU engine).
#pragma once
#include <map>
#include <mutex>
#include <string>
#include <utility>
#include "GpuEngine.h"
#include "CudaDevice.h"
#include "OpenClDevice.h"
#include "MetalDevice.h"

namespace film { namespace gpu {

enum HostApi { HOST_NONE = 0, HOST_CUDA, HOST_OPENCL, HOST_METAL };
struct HostGpu { HostApi api = HOST_NONE; void* queue = nullptr; };   // queue: CUstream / cl_command_queue / id<MTLCommandQueue>

// renders a small frame on the device and compares it with the CPU engine
// one self-test frame: CPU engine vs the device, same parameters. highlights = bright blocks on a dark background (scene-linear 6).
inline bool selfTestFrame(Device& dev, std::string& log, const char* name, const Params& p, int W, int H, bool highlights) {
    std::vector<float> src((size_t)W * H * 4), cpu((size_t)W * H * 4), out((size_t)W * H * 4, -9.0f);
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            float v;
            if (!highlights) v = y < H / 2 ? (float)x / W : ((x > W / 3 && x < W / 2) ? 6.0f : 0.05f);
            else {
                v = 0.04f + 0.02f * (float)x / W;
                if (x > W * 2 / 5 && x < W * 4 / 5 && y > H / 2 && y < H * 17 / 20) v = 6.0f;      // wide bright area
                if (x > W / 8 && x < W / 8 + W / 40 && y > H / 8 && y < H * 3 / 5) v = 4.0f;         // thin bright bar
            }
            float* q = &src[((size_t)y * W + x) * 4];
            q[0] = srcEncode(p.srcSpace, v); q[1] = srcEncode(p.srcSpace, v * 0.7f + 0.02f); q[2] = srcEncode(p.srcSpace, v * 0.4f + 0.01f); q[3] = 1.0f;
        }
    renderFrame(p, src.data(), cpu.data(), W, H);
    Renderer r(dev);
    if (!r.render(p, src.data(), out.data(), W, H)) { log += std::string("Self-test (") + name + "): GPU render failed.\n"; return false; }
    double maxd = 0;
    for (size_t i = 0; i < cpu.size(); ++i) { double d = std::fabs((double)cpu[i] - out[i]); if (!(d == d)) d = 1e9; if (d > maxd) maxd = d; }
    char buf[160]; std::snprintf(buf, sizeof(buf), "Self-test (%s, %dx%d): max difference to CPU engine %.2e\n", name, W, H, maxd);
    log += buf;
    if (maxd > 6e-3) { log += "Self-test FAILED (GPU result differs from CPU); backend rejected.\n"; return false; }
    return true;
}

// Three frames: a tiny one, a small Camcorder-mode one, and a larger one that exercises what only shows up on real frames: every blur kernel split into many
// segments per line, the reduced-resolution blur paths (halation at the largest radius, bloom, aura, acutance) and the grain Size
// edge boost. A device or driver that gets any of these wrong is rejected (the CPU engine is used instead of showing a damaged picture).
inline bool selfTest(Device& dev, std::string& log) {
    Params p; p.instanceSeed = 1; p.time = 3; p.weaveStyle = 1; p.dustStyle = 2; p.fineDetail = 0.3f; p.auraStrength = 0.3f; p.negStock = 8;
    if (!selfTestFrame(dev, log, "small", p, 96, 54, false)) return false;
    Params c; c.mode = MODE_CAMCORDER; c.camcStyle = 2; c.instanceSeed = 7; c.time = 4; c.display = DISP_SRGB; c.camcScan = 1.0f; c.camcJpeg = 0.4f; c.camcGlitch = 0.5f;
    if (!selfTestFrame(dev, log, "camcorder", c, 160, 90, false)) return false;
    Params q; q.instanceSeed = 5; q.time = 2; q.halRadius = 4.0f; q.bloomEnable = true; q.auraStrength = 0.3f; q.fineDetail = 0.3f; q.coarseDetail = -0.3f;
    q.grainSize = 2.0f; q.grainStrength = 1.5f;
    return selfTestFrame(dev, log, "large, all blur paths", q, 960, 540, true);
}

inline const char* forcedBackend() { return std::getenv("OPENFILM_GPU_BACKEND"); }   // cuda | opencl | metal | cpu (diagnostics)
inline bool wanted(const char* name) { const char* f = forcedBackend(); return !f || std::strcmp(f, name) == 0; }

// own-context device: best available backend that passes the self-test
inline std::unique_ptr<Device> createOwnDevice(const char* source, std::string& log) {
    const char* f = forcedBackend();
    if (f && std::strcmp(f, "cpu") == 0) { log += "OPENFILM_GPU_BACKEND=cpu: GPU disabled.\n"; return nullptr; }
    std::vector<std::string> order;
#if defined(__APPLE__)
    order.push_back("metal"); order.push_back("opencl");
#else
    order.push_back("cuda"); order.push_back("opencl");
#endif
    for (size_t i = 0; i < order.size(); ++i) {
        if (!wanted(order[i].c_str())) continue;
        std::string l = "[" + order[i] + "] ";
        std::unique_ptr<Device> d;
        if (order[i] == "cuda") d = CudaDevice::createOwn(source, l);
        else if (order[i] == "metal") d = createMetalDevice(source, nullptr, l);
        else { std::unique_ptr<OpenClDevice> oc = OpenClDevice::create(source, l); if (oc) d = std::unique_ptr<Device>(oc.release()); }
        if (d) { l += std::string("device: ") + d->name() + "\n"; if (selfTest(*d, l)) { log += l; return d; } }
        log += l;
    }
    return nullptr;
}

inline bool renderOwn(const Params& P, const float* src, float* dst, int W, int H) {
    return tryRender(createOwnDevice, P, src, dst, W, H);
}

// ------------------------------------------------------------------ zero-copy (host GPU frames)
struct HostState {
    std::mutex m;
    std::unique_ptr<Device> dev;
    std::unique_ptr<Renderer> r;
    bool tried = false;
    int failures = 0, logged = 0;
};

// Returns false only when the host's GPU buffers cannot be reached at all (no device could be created for them). When the
// device works but must not render (self-test failed, repeated failures, Use GPU off, OPENFILM_GPU_BACKEND=cpu), the frame is
// processed by the CPU engine through the device buffers instead of failing the render.
inline bool renderHost(const HostGpu& h, const char* source, const Params& P, void* srcMem, int srcRowFloats, void* dstMem, int dstRowFloats, int W, int H) {
    static std::mutex mapM;
    static std::map<std::pair<int, void*>, std::unique_ptr<HostState> > states;
    void* key = h.queue;
    if (h.api == HOST_CUDA) key = CudaDevice::currentContext();     // one module per CUDA context, whichever stream the host uses
    HostState* st;
    {
        std::lock_guard<std::mutex> l(mapM);
        std::unique_ptr<HostState>& slot = states[std::make_pair((int)h.api, key)];
        if (!slot) slot.reset(new HostState());
        st = slot.get();
    }
    std::lock_guard<std::mutex> lock(st->m);
    if (!st->tried) {
        st->tried = true;
        std::string log = "--- CoGem Pro host GPU init (";
        log += h.api == HOST_CUDA ? "CUDA" : (h.api == HOST_OPENCL ? "OpenCL" : "Metal");
        log += ") ---\n";
        const char* f = forcedBackend();
        const bool cpuOnly = f && std::strcmp(f, "cpu") == 0;
        // the device is created in every case: it also moves the frames for the CPU engine
        if (h.api == HOST_CUDA) st->dev = CudaDevice::createHost(source, log);
        else if (h.api == HOST_OPENCL) { std::unique_ptr<OpenClDevice> oc = OpenClDevice::createFromQueue(h.queue, source, log); if (oc) st->dev = std::unique_ptr<Device>(oc.release()); }
        else st->dev = createMetalDevice(source, h.queue, log);
        if (st->dev) {
            log += std::string("device: ") + st->dev->name() + "\n";
            if (cpuOnly) log += "OPENFILM_GPU_BACKEND=cpu: frames go through the CPU engine.\n";
            else if (!st->dev->canCompute()) log += "Kernels unavailable on this device: frames go through the CPU engine.\n";
            else if (selfTest(*st->dev, log)) st->r.reset(new Renderer(*st->dev));
            else log += "Frames go through the CPU engine instead.\n";
        }
        log += st->r ? "Host GPU path ACTIVE (zero-copy)\n" : (st->dev ? "Host GPU frames processed by the CPU engine\n" : "Host GPU path unavailable\n");
        gpuLog(log);
    }
    if (!st->dev) return false;
    st->dev->setQueue(h.queue);
    Buf s; s.h = srcMem; s.bytes = (size_t)srcRowFloats * 4 * H;
    Buf d; d.h = dstMem; d.bytes = (size_t)dstRowFloats * 4 * H;
    if (st->r && P.useGpu) {
        if (st->r->renderExternal(P, s, srcRowFloats, d, dstRowFloats, W, H)) { st->failures = 0; return true; }
        if (st->logged < 3) { ++st->logged; gpuLog("Host GPU render failed for a frame; using CPU through device buffers.\n"); }
        if (++st->failures >= 5) { st->r.reset(); gpuLog("Host GPU rendering disabled after repeated failures; the CPU engine is used from now on.\n"); }
    }

    // CPU engine through the device buffers (Use GPU off, GPU rendering unavailable, or it failed for this frame)
    std::vector<float> raw((size_t)srcRowFloats * H), in((size_t)W * H * 4), out((size_t)W * H * 4), rawOut((size_t)dstRowFloats * H);
    if (!st->dev->read(s, raw.data(), raw.size() * sizeof(float))) return false;
    for (int y = 0; y < H; ++y) std::memcpy(&in[(size_t)y * W * 4], &raw[(size_t)y * srcRowFloats], sizeof(float) * 4 * (size_t)W);
    renderFrame(P, in.data(), out.data(), W, H);
    for (int y = 0; y < H; ++y) std::memcpy(&rawOut[(size_t)y * dstRowFloats], &out[(size_t)y * W * 4], sizeof(float) * 4 * (size_t)W);
    return st->dev->write(d, rawOut.data(), rawOut.size() * sizeof(float));
}

}} // namespace film::gpu
