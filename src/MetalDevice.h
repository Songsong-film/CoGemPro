// CoGem Pro - Metal backend (macOS). Implemented in MetalDevice.mm; on other platforms the factory returns nullptr.
#pragma once
#include <memory>
#include <string>
#include "GpuDevice.h"

namespace film { namespace gpu {

#if defined(__APPLE__)
// hostQueue == nullptr: own device (system default GPU), data copied to / from the CPU (shared memory)
// hostQueue != nullptr: the host application's id<MTLCommandQueue>; its id<MTLBuffer> frames are used without copies
std::unique_ptr<Device> createMetalDevice(const char* clSource, void* hostQueue, std::string& log);
#else
inline std::unique_ptr<Device> createMetalDevice(const char*, void*, std::string& log) { log += "Metal is only available on macOS.\n"; return nullptr; }
#endif

}} // namespace film::gpu
