// prints film_idx.h + film_kernels.cl translated to a dialect:  translate_tool cuda|metal
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include "../src/gpu/KernelTranslate.h"
static std::string slurp(const char* p) { std::ifstream f(p); std::stringstream ss; ss << f.rdbuf(); return ss.str(); }
int main(int argc, char** argv) {
    if (argc < 2) return 2;
    std::string src = slurp("src/gpu/film_idx.h") + slurp("src/gpu/film_kernels.cl");
    std::string out = film::gpu::translateKernels(src, std::string(argv[1]) == "metal" ? film::gpu::DIALECT_METAL : film::gpu::DIALECT_CUDA);
    std::fwrite(out.data(), 1, out.size(), stdout);
    return 0;
}
