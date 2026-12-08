// CoGem Pro - build tool: compiles the CUDA kernels to PTX with NVRTC (the CUDA Toolkit's runtime compiler), the very
// compiler and source the plug-in would use at run time. Unlike nvcc it needs no host compiler, so it works with any Visual
// Studio / gcc version. Usage: gen_ptx <film_idx.h> <film_kernels.cl> <out.ptx> [arch] [toolkit_dir]
//   arch         compute_XX number to target (default: the lowest the NVRTC supports; PTX runs on that and every newer GPU)
//   toolkit_dir  CUDA Toolkit root to look in first (CUDA_PATH is tried too)
// Exit codes: 0 ok, 1 error (message on stderr), 3 NVRTC not found.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#if defined(_WIN32)
#  ifndef NOMINMAX
#    define NOMINMAX            // windows.h's min/max macros break std::min in KernelTranslate.h
#  endif
#  define WIN32_LEAN_AND_MEAN
#  include <windows.h>
#else
#  include <dirent.h>
#  include <dlfcn.h>
#endif
#include "gpu/KernelTranslate.h"

namespace {
bool readAll(const char* p, std::string& s) {
    std::ifstream f(p, std::ios::binary);
    if (!f) return false;
    std::stringstream ss; ss << f.rdbuf(); s = ss.str();
    return true;
}
// NVRTC loads its companion library (nvrtc-builtins) by name when compiling; a toolkit that is not on PATH /
// LD_LIBRARY_PATH (e.g. the pip wheel used by CI) needs it made findable: the DLL directory on Windows, a preload on Linux.
void* openLib(const std::string& n) {
    const size_t sl = n.find_last_of("/\\");
    const std::string dir = sl == std::string::npos ? std::string() : n.substr(0, sl);
#if defined(_WIN32)
    if (!dir.empty()) SetDllDirectoryA(dir.c_str());
    void* l = (void*)LoadLibraryExA(n.c_str(), nullptr, dir.empty() ? 0 : 0x8 /*LOAD_WITH_ALTERED_SEARCH_PATH*/);
    if (!l && !dir.empty()) SetDllDirectoryA(nullptr);
    return l;
#else
    void* l = dlopen(n.c_str(), RTLD_LAZY | RTLD_LOCAL);
    if (l && !dir.empty())
        if (DIR* d = opendir(dir.c_str())) {
            while (dirent* e = readdir(d))
                if (std::string(e->d_name).compare(0, 21, "libnvrtc-builtins.so.") == 0) dlopen((dir + "/" + e->d_name).c_str(), RTLD_LAZY | RTLD_GLOBAL);
            closedir(d);
        }
    return l;
#endif
}
void* sym(void* l, const char* n) {
#if defined(_WIN32)
    return (void*)GetProcAddress((HMODULE)l, n);
#else
    return dlsym(l, n);
#endif
}
typedef void* Prog;
typedef int (*CreateF)(Prog*, const char*, const char*, int, const char* const*, const char* const*);
typedef int (*CompileF)(Prog, int, const char* const*);
typedef int (*SizeF)(Prog, size_t*);
typedef int (*GetF)(Prog, char*);
typedef int (*DestroyF)(Prog*);
typedef int (*NumF)(int*);
typedef int (*ArchsF)(int*);
}

int main(int argc, char** argv) {
    if (argc < 4 || argc > 6) { std::fprintf(stderr, "usage: gen_ptx <film_idx.h> <film_kernels.cl> <out.ptx> [arch] [toolkit_dir]\n"); return 1; }
    std::string idx, cl;
    if (!readAll(argv[1], idx) || !readAll(argv[2], cl)) { std::fprintf(stderr, "gen_ptx: cannot read input\n"); return 1; }
    const std::string src = film::gpu::translateKernels(idx + "\n" + cl, film::gpu::DIALECT_CUDA);   // same as the run-time path
    int wantArch = argc >= 5 ? std::atoi(argv[4]) : 0;

    // look for NVRTC: the given toolkit, CUDA_PATH, then the system's usual places
    std::vector<std::string> roots;
    if (argc == 6 && argv[5][0]) roots.push_back(argv[5]);
    if (const char* cp = std::getenv("CUDA_PATH")) roots.push_back(cp);
    std::vector<std::string> names;
#if defined(_WIN32)
    static const char* const v[] = {"nvrtc64_130_0.dll", "nvrtc64_120_0.dll", "nvrtc64_112_0.dll", "nvrtc64_111_0.dll", "nvrtc64_110_0.dll", "nvrtc64_102_0.dll", "nvrtc64_101_0.dll"};
    for (size_t r = 0; r < roots.size(); ++r)
        for (size_t i = 0; i < sizeof(v) / sizeof(v[0]); ++i) { names.push_back(roots[r] + "\\bin\\" + v[i]); names.push_back(roots[r] + "\\bin\\x64\\" + v[i]); }
    for (size_t i = 0; i < sizeof(v) / sizeof(v[0]); ++i) names.push_back(v[i]);
#else
    static const char* const v[] = {"libnvrtc.so.13", "libnvrtc.so.12", "libnvrtc.so.11.2", "libnvrtc.so.11.1", "libnvrtc.so.11.0", "libnvrtc.so"};
    for (size_t r = 0; r < roots.size(); ++r)
        for (size_t i = 0; i < sizeof(v) / sizeof(v[0]); ++i) { names.push_back(roots[r] + "/lib64/" + v[i]); names.push_back(roots[r] + "/lib/" + v[i]); }
    for (size_t i = 0; i < sizeof(v) / sizeof(v[0]); ++i) names.push_back(v[i]);
    for (size_t i = 0; i < sizeof(v) / sizeof(v[0]); ++i) names.push_back(std::string("/usr/local/cuda/lib64/") + v[i]);
#endif
    void* lib = nullptr; std::string used;
    for (size_t i = 0; i < names.size() && !lib; ++i) { lib = openLib(names[i]); if (lib) used = names[i]; }
    if (!lib) { std::fprintf(stderr, "gen_ptx: NVRTC not found (is the CUDA Toolkit's nvrtc component installed?)\n"); return 3; }

    CreateF create = (CreateF)sym(lib, "nvrtcCreateProgram");
    CompileF compile = (CompileF)sym(lib, "nvrtcCompileProgram");
    SizeF ptxSize = (SizeF)sym(lib, "nvrtcGetPTXSize"), logSize = (SizeF)sym(lib, "nvrtcGetProgramLogSize");
    GetF getPtx = (GetF)sym(lib, "nvrtcGetPTX"), getLog = (GetF)sym(lib, "nvrtcGetProgramLog");
    DestroyF destroy = (DestroyF)sym(lib, "nvrtcDestroyProgram");
    NumF numArchs = (NumF)sym(lib, "nvrtcGetNumSupportedArchs");
    ArchsF archs = (ArchsF)sym(lib, "nvrtcGetSupportedArchs");
    if (!create || !compile || !ptxSize || !getPtx || !logSize || !getLog || !destroy) { std::fprintf(stderr, "gen_ptx: %s lacks required entry points\n", used.c_str()); return 1; }

    // candidates: the requested one, else the supported ones from the lowest up (lowest first: widest GPU range)
    std::vector<int> cand;
    if (wantArch > 0) cand.push_back(wantArch);
    else {
        int n = 0;
        if (numArchs && archs && numArchs(&n) == 0 && n > 0) {
            std::vector<int> a((size_t)n);
            if (archs(a.data()) == 0) { std::sort(a.begin(), a.end()); cand = a; if (cand.size() > 3) cand.resize(3); }
        }
        if (cand.empty()) { cand.push_back(52); cand.push_back(60); cand.push_back(75); }
    }
    for (size_t k = 0; k < cand.size(); ++k) {
        Prog p = nullptr;
        if (create(&p, src.c_str(), "film_kernels.cu", 0, nullptr, nullptr) != 0) { std::fprintf(stderr, "gen_ptx: nvrtcCreateProgram failed\n"); return 1; }
        const std::string arch = "--gpu-architecture=compute_" + std::to_string(cand[k]);
        const char* opts[] = {arch.c_str(), "--std=c++14"};
        const int cr = compile(p, 2, opts);
        if (cr == 0) {
            size_t ps = 0; ptxSize(p, &ps);
            std::string ptx(ps, '\0'); getPtx(p, &ptx[0]);
            destroy(&p);
            while (!ptx.empty() && ptx.back() == '\0') ptx.pop_back();
            std::ofstream o(argv[3], std::ios::binary);
            o << ptx;
            if (!o) { std::fprintf(stderr, "gen_ptx: cannot write %s\n", argv[3]); return 1; }
            std::printf("compute_%d via %s\n", cand[k], used.c_str());
            return 0;
        }
        size_t ls = 0; logSize(p, &ls);
        std::string lg(ls ? ls : 1, '\0'); if (ls) getLog(p, &lg[0]);
        std::fprintf(stderr, "gen_ptx: NVRTC compile for compute_%d failed:\n%s\n", cand[k], lg.c_str());
        destroy(&p);
    }
    return 1;
}
