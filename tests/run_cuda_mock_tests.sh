#!/usr/bin/env bash
# CUDA backend control flow without a GPU (Linux): a fake libcuda / libnvrtc stand in for the driver and NVRTC.
#  own          NVRTC older than the GPU (fake GPU compute_120, NVRTC up to compute_90): falls back to compute_90; module and
#               primary context are released when the device is destroyed
#  own (no list) same with an NVRTC without nvrtcGetSupportedArchs: tries 120, 100, 90
#  ownnonvrtc   no NVRTC: own-context CUDA is not created (OpenCL is used)
#  hostnonvrtc  no NVRTC with the host's CUDA frames: frames processed by the CPU engine, identical to it, no kernel launched
#  host         kernels compile but fail to run: self-test rejects them, frames processed by the CPU engine
#  ownptx       kernels precompiled at build time, no NVRTC: CUDA works with the driver alone
#  ownnonvrtc + bad PTX: the driver rejects the PTX and there is no NVRTC: no own CUDA device (OpenCL)
#  ownbadptx    the driver rejects the PTX: NVRTC compiles the kernels instead
#  host + PTX   host frames with precompiled kernels and no NVRTC (kernels fail to run in the fake: CPU engine)
set -e
cd "$(dirname "$0")/.."
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
mkdir -p "$T/cu" "$T/nv"
gcc -shared -fPIC tests/cuda_mock/fake_cuda.c -o "$T/cu/libcuda.so.1"
gcc -shared -fPIC tests/cuda_mock/fake_nvrtc.c -o "$T/nv/libnvrtc.so.12"
g++ -std=c++14 -O1 -pthread -Isrc tests/cuda_mock/test_cuda_fallback.cpp -o "$T/t" -ldl
CL=src/gpu/film_kernels.cl
export TMPDIR="$T"
LD_LIBRARY_PATH="$T/cu:$T/nv" "$T/t" own $CL | tail -1
MOCK_NOLIST=1 LD_LIBRARY_PATH="$T/cu:$T/nv" "$T/t" own $CL | tail -1
LD_LIBRARY_PATH="$T/cu" "$T/t" ownnonvrtc $CL | tail -1
MOCK_HOSTCTX=1 LD_LIBRARY_PATH="$T/cu" "$T/t" hostnonvrtc $CL | tail -1
MOCK_HOSTCTX=1 LD_LIBRARY_PATH="$T/cu:$T/nv" "$T/t" host $CL | tail -1
LD_LIBRARY_PATH="$T/cu" "$T/t" ownptx $CL "// fake PTX" | tail -1
LD_LIBRARY_PATH="$T/cu" "$T/t" ownnonvrtc $CL "bad PTX" | tail -1
LD_LIBRARY_PATH="$T/cu:$T/nv" "$T/t" ownbadptx $CL "bad PTX" | tail -1
MOCK_HOSTCTX=1 LD_LIBRARY_PATH="$T/cu" "$T/t" host $CL "// fake PTX" | tail -1
echo "CUDA MOCK TESTS OK"
