// CUDA fallback test with a fake driver: see tests/run_cuda_mock_tests.sh
#include <dlfcn.h>
#include <fstream>
#include <sstream>
#include <cstdio>
#include "GpuBackends.h"
using namespace film;
static int sym(const char* lib, const char* n) { void* h = dlopen(lib, RTLD_LAZY | RTLD_NOLOAD); if (!h) return -1; return ((int(*)())dlsym(h, n))(); }
int main(int argc, char** argv) {
    std::ifstream f(argv[2]); std::stringstream ss; ss << f.rdbuf(); const std::string cl = ss.str();
    std::string mode = argv[1], log; bool ok = true;
    if (argc > 3) gpu::setCudaPtx(argv[3]);               // kernels precompiled at build time (fake PTX)
    if (mode == "own") {
        { std::unique_ptr<gpu::Device> d = gpu::CudaDevice::createOwn(cl.c_str(), log);
          ok = d && d->canCompute(); }
        const char* tried = ((const char*(*)())dlsym(dlopen("libnvrtc.so.12", RTLD_LAZY | RTLD_NOLOAD), "mock_tried"))();
        std::printf("%s---\ntried: %s\nunloads %d releases %d\n", log.c_str(), tried, sym("libcuda.so.1", "mock_unloads"), sym("libcuda.so.1", "mock_releases"));
        ok = ok && sym("libcuda.so.1", "mock_unloads") == 1 && sym("libcuda.so.1", "mock_releases") == 1;
    } else if (mode == "ownptx") {             // precompiled PTX, no NVRTC: CUDA works with the driver alone
        { std::unique_ptr<gpu::Device> d = gpu::CudaDevice::createOwn(cl.c_str(), log); ok = d && d->canCompute(); }
        std::printf("%s", log.c_str());
        ok = ok && log.find("precompiled CUDA kernels (PTX") != std::string::npos && sym("libcuda.so.1", "mock_unloads") == 1;
    } else if (mode == "ownbadptx") {          // PTX rejected by the driver: NVRTC is used instead
        { std::unique_ptr<gpu::Device> d = gpu::CudaDevice::createOwn(cl.c_str(), log); ok = d && d->canCompute(); }
        std::printf("%s", log.c_str());
        ok = ok && log.find("could not be loaded") != std::string::npos && log.find("compute_90") != std::string::npos;
    } else if (mode == "ownnonvrtc") {
        std::unique_ptr<gpu::Device> d = gpu::CudaDevice::createOwn(cl.c_str(), log);
        std::printf("%s", log.c_str()); ok = !d;
    } else {  // host: renderHost must give the CPU engine's picture without running kernels
        const int W = 64, H = 36; const int row = W * 4 + 8;            // padded rows like a host buffer
        std::vector<float> src((size_t)row * H, 0), dst((size_t)row * H, -1), in((size_t)W * H * 4), ref((size_t)W * H * 4);
        for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) for (int c = 0; c < 4; ++c) {
            float v = c == 3 ? 1.0f : 0.1f + 0.8f * (float)(x + c * 7) / W * (float)(y + 3) / H;
            src[(size_t)y * row + x * 4 + c] = v; in[((size_t)y * W + x) * 4 + c] = v; }
        Params P; P.instanceSeed = 3;
        renderFrame(P, in.data(), ref.data(), W, H);
        gpu::HostGpu h; h.api = gpu::HOST_CUDA; h.queue = (void*)0x1;
        bool r = gpu::renderHost(h, cl.c_str(), P, src.data(), row, dst.data(), row, W, H);
        double md = 0; for (int y = 0; y < H; ++y) for (int x = 0; x < W * 4; ++x) md = std::max(md, (double)std::fabs(dst[(size_t)y * row + x] - ref[(size_t)y * W * 4 + x]));
        std::printf("renderHost=%d maxdiff=%g launches=%d\n", r, md, sym("libcuda.so.1", "mock_launches"));
        ok = r && md == 0;
        if (mode == "hostnonvrtc") ok = ok && sym("libcuda.so.1", "mock_launches") == 0;
    }
    std::printf("%s %s\n", mode.c_str(), ok ? "OK" : "FAIL"); return ok ? 0 : 1;
}
