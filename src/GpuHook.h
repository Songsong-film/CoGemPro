// CoGem Pro - tells the render action which GPU API the host (DaVinci Resolve) asked for
#pragma once
#include "GpuBackends.h"
namespace film { namespace gpu {
// valid only inside a render action: api != HOST_NONE when the host's frames are GPU buffers (CUDA / OpenCL / Metal)
HostGpu currentHostGpu();
}}
