// CoGem Pro - mechanical translation of the OpenCL C kernels (film_kernels.cl) to CUDA C++ and to Metal (MSL).
// One kernel source is maintained; the other dialects are produced at run time. Every translated kernel gets a trailing
// "film_n" argument (the number of work-items) so the host can launch whole thread-groups safely.
#pragma once
#include <string>
#include <vector>
#include <cctype>

namespace film { namespace gpu {

enum Dialect { DIALECT_CUDA, DIALECT_METAL };

namespace detail {

inline std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && std::isspace((unsigned char)s[a])) ++a;
    while (b > a && std::isspace((unsigned char)s[b - 1])) --b;
    return s.substr(a, b - a);
}

inline void replaceAll(std::string& s, const std::string& from, const std::string& to) {
    for (size_t p = 0; (p = s.find(from, p)) != std::string::npos; p += to.size()) s.replace(p, from.size(), to);
}

inline bool startsWith(const std::string& s, const char* p) { return s.compare(0, std::string(p).size(), p) == 0; }

// splits "a, b, c" at top level
inline std::vector<std::string> splitParams(const std::string& s) {
    std::vector<std::string> out; std::string cur; int depth = 0;
    for (size_t i = 0; i < s.size(); ++i) {
        const char c = s[i];
        if (c == '(' || c == '[') ++depth;
        if (c == ')' || c == ']') --depth;
        if (c == ',' && depth == 0) { out.push_back(trim(cur)); cur.clear(); } else cur += c;
    }
    if (!trim(cur).empty()) out.push_back(trim(cur));
    return out;
}

// "type name" -> {type, name} (the name is the last identifier)
inline void splitDecl(const std::string& p, std::string& type, std::string& name) {
    size_t e = p.size();
    while (e > 0 && (std::isalnum((unsigned char)p[e - 1]) || p[e - 1] == '_')) --e;
    name = p.substr(e);
    type = trim(p.substr(0, e));
}

// Metal address spaces for one parameter of a helper function or kernel
inline std::string metalParam(const std::string& p, int bufferIndex /* -1: helper function */) {
    std::string type, name; splitDecl(p, type, name);
    std::string t = type;
    bool isPtr = t.find('*') != std::string::npos;
    std::string space;
    if (t.find("__global") != std::string::npos) space = "device";
    else if (t.find("__constant") != std::string::npos) space = "constant";
    else if (isPtr) space = "thread";
    replaceAll(t, "__global", ""); replaceAll(t, "__constant", ""); t = trim(t);
    std::string out;
    if (isPtr) out = space + " " + t + " " + name;
    else if (bufferIndex >= 0) out = "constant " + t + "& " + name;
    else out = t + " " + name;
    if (bufferIndex >= 0) out += " [[buffer(" + std::to_string(bufferIndex) + ")]]";
    return out;
}

// finds the matching ')' for the '(' at pos
inline size_t matchParen(const std::string& s, size_t pos) {
    int depth = 0;
    for (size_t i = pos; i < s.size(); ++i) {
        if (s[i] == '(') ++depth;
        else if (s[i] == ')') { if (--depth == 0) return i; }
    }
    return std::string::npos;
}

} // namespace detail

inline std::string translateKernels(const std::string& cl, Dialect d) {
    using namespace detail;
    std::string out;
    size_t pos = 0;
    while (pos < cl.size()) {
        // next kernel or static helper definition
        size_t k = cl.find("__kernel void ", pos);
        size_t h = cl.find("static ", pos);
        size_t next = std::min(k, h);
        if (next == std::string::npos) { out += cl.substr(pos); break; }
        out += cl.substr(pos, next - pos);
        const bool isKernel = (next == k);
        size_t lp = cl.find('(', next);
        size_t rp = matchParen(cl, lp);
        if (lp == std::string::npos || rp == std::string::npos) { out += cl.substr(next); break; }
        std::string head = cl.substr(next, lp - next);               // e.g. "__kernel void k_decode"
        std::vector<std::string> params = splitParams(cl.substr(lp + 1, rp - lp - 1));
        size_t brace = cl.find_first_not_of(" \t\r\n", rp + 1);       // body start ('{') or ';' for prototypes
        if (d == DIALECT_CUDA) {
            std::string sig;
            for (size_t i = 0; i < params.size(); ++i) sig += (i ? ", " : "") + params[i];
            if (isKernel) sig += (params.empty() ? "" : ", ") + std::string("unsigned int film_n");
            out += head + "(" + sig + ")";
        } else {
            std::string sig;
            if (isKernel) {
                std::string nm = trim(head.substr(std::string("__kernel void ").size()));
                head = "kernel void " + nm;
                for (size_t i = 0; i < params.size(); ++i) sig += (i ? ", " : "") + metalParam(params[i], (int)i);
                sig += (params.empty() ? "" : ", ") + std::string("constant uint& film_n [[buffer(30)]], uint gid [[thread_position_in_grid]]");
            } else {
                // helper: "static float f" -> "inline float f"
                if (startsWith(head, "static ")) head = "inline " + head.substr(7);
                for (size_t i = 0; i < params.size(); ++i) sig += (i ? ", " : "") + metalParam(params[i], -1);
            }
            out += head + "(" + sig + ")";
        }
        pos = rp + 1;
        if (isKernel && brace != std::string::npos && cl[brace] == '{') {
            // copy up to and including '{', then add the work-item guard
            out += cl.substr(pos, brace + 1 - pos);
            out += d == DIALECT_CUDA ? "\n    if ((unsigned int)get_global_id(0) >= film_n) return;"
                                      : "\n    if (gid >= film_n) return;";
            pos = brace + 1;
        }
    }
    if (d == DIALECT_CUDA) {
        std::string pre =
            "typedef unsigned int uint;\n"
            "#define get_global_id(d) ((size_t)blockIdx.x * (size_t)blockDim.x + (size_t)threadIdx.x)\n"
            "#define __kernel extern \"C\" __global__\n"
            "#define __global\n"
            "#define __constant\n"
            "#define static static __device__ __forceinline__\n";
        return pre + out;
    }
    replaceAll(out, "get_global_id(0)", "gid");
    replaceAll(out, "__global", "device");
    replaceAll(out, "__constant", "constant");
    return "#include <metal_stdlib>\nusing namespace metal;\n" + out;
}

}} // namespace film::gpu
