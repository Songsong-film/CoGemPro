// CoGem Pro - build tool: writes the CUDA translation of the kernels (the exact source the plug-in would give NVRTC at run
// time), so that nvcc can compile it to PTX ahead of time. Usage: gen_cuda <film_idx.h> <film_kernels.cl> <out.cu>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include "gpu/KernelTranslate.h"

static bool readAll(const char* p, std::string& s) {
    std::ifstream f(p, std::ios::binary);
    if (!f) return false;
    std::stringstream ss; ss << f.rdbuf(); s = ss.str();
    return true;
}

int main(int argc, char** argv) {
    if (argc != 4) { std::fprintf(stderr, "usage: gen_cuda <film_idx.h> <film_kernels.cl> <out.cu>\n"); return 2; }
    std::string idx, cl;
    if (!readAll(argv[1], idx) || !readAll(argv[2], cl)) { std::fprintf(stderr, "gen_cuda: cannot read input\n"); return 1; }
    const std::string src = idx + "\n" + cl;      // same concatenation as the embedded kFilmKernelsSrc (CMakeLists.txt)
    std::ofstream o(argv[3], std::ios::binary);
    o << film::gpu::translateKernels(src, film::gpu::DIALECT_CUDA);
    return o ? 0 : 1;
}
