#!/usr/bin/env bash
# Translates the kernels to CUDA C++ and Metal, compiles each translation as C++ on the CPU and compares with the CPU engine.
set -e
cd "$(dirname "$0")/.."
mkdir -p build_t
g++ -std=c++14 -O1 tests/translate_tool.cpp -o build_t/translate_tool
./build_t/translate_tool cuda  > build_t/film_kernels_cuda.inc
./build_t/translate_tool metal > build_t/film_kernels_metal.inc
echo "== CUDA translation";  g++ -std=c++14 -O1 -pthread -Wno-attributes -DTEST_CUDA  -DTRANSLATED='"../build_t/film_kernels_cuda.inc"'  -Itests/shim tests/test_dialect.cpp -o build_t/t_cuda  && ./build_t/t_cuda
echo "== Metal translation"; g++ -std=c++14 -O1 -pthread -Wno-attributes -DTEST_METAL -DTRANSLATED='"../build_t/film_kernels_metal.inc"' -Itests/shim tests/test_dialect.cpp -o build_t/t_metal && ./build_t/t_metal
