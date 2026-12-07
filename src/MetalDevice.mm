// CoGem Pro - Metal backend. The OpenCL C kernels are translated to Metal Shading Language at run time and
// compiled with newLibraryWithSource, so no offline Metal toolchain is needed.
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#include <cstring>
#include <map>
#include <vector>
#include "MetalDevice.h"
#include "gpu/KernelTranslate.h"

namespace film { namespace gpu {

namespace {

class MetalDevice : public Device {
public:
    ~MetalDevice() override { finish(); }

    bool init(const char* clSource, void* hostQueue, std::string& log) {
        @autoreleasepool {
            hostMode_ = hostQueue != nullptr;
            if (hostMode_) {
                queue_ = (__bridge id<MTLCommandQueue>)hostQueue;
                dev_ = [queue_ device];
            } else {
                dev_ = MTLCreateSystemDefaultDevice();
                if (dev_) queue_ = [dev_ newCommandQueue];
            }
            if (!dev_ || !queue_) { log += "No Metal device.\n"; return false; }
            name_ = std::string("Metal: ") + [[dev_ name] UTF8String] + (hostMode_ ? " (host queue)" : "");

            const std::string msl = translateKernels(clSource, DIALECT_METAL);
            NSError* err = nil;
            MTLCompileOptions* opts = [[MTLCompileOptions alloc] init];
            lib_ = [dev_ newLibraryWithSource:[NSString stringWithUTF8String:msl.c_str()] options:opts error:&err];
            if (!lib_) {
                log += std::string("Metal shader compile failed: ") + (err ? [[err localizedDescription] UTF8String] : "unknown error") + "\n";
                return false;
            }
            for (size_t i = 0; i < kNumKernels; ++i) {
                id<MTLFunction> fn = [lib_ newFunctionWithName:[NSString stringWithUTF8String:kKernelNames[i]]];
                if (!fn) { log += std::string("Missing Metal kernel: ") + kKernelNames[i] + "\n"; return false; }
                NSError* perr = nil;
                id<MTLComputePipelineState> pso = [dev_ newComputePipelineStateWithFunction:fn error:&perr];
                if (!pso) { log += std::string("Metal pipeline failed for ") + kKernelNames[i] + ": " + (perr ? [[perr localizedDescription] UTF8String] : "") + "\n"; return false; }
                pso_[kKernelNames[i]] = pso;
            }
            return true;
        }
    }

    const char* name() const override { return name_.c_str(); }
    void setQueue(void* q) override { if (hostMode_ && q) queue_ = (__bridge id<MTLCommandQueue>)q; }
    void* deviceHandle() const { return (__bridge void*)dev_; }

    Buf alloc(size_t bytes) override {
        Buf b;
        @autoreleasepool {
            id<MTLBuffer> m = [dev_ newBufferWithLength:bytes options:MTLResourceStorageModeShared];
            if (m) { b.h = (void*)CFBridgingRetain(m); b.bytes = bytes; }
        }
        return b;
    }
    void release(Buf& b) override { if (b.h) { finish(); CFBridgingRelease(b.h); } b = Buf(); }
    bool write(const Buf& b, const void* s, size_t n) override {
        if (!b.h) return false;
        finish();                                       // the GPU must not be reading the buffer while the CPU writes it
        id<MTLBuffer> m = (__bridge id<MTLBuffer>)b.h;
        if (n > [m length]) return false;
        std::memcpy([m contents], s, n);
        return true;
    }
    bool read(const Buf& b, void* d, size_t n) override {
        if (!b.h || !finish()) return false;
        id<MTLBuffer> m = (__bridge id<MTLBuffer>)b.h;
        if (n > [m length] || [m storageMode] == MTLStorageModePrivate) return false;
        std::memcpy(d, [m contents], n);
        return true;
    }
    bool sync() override { return finish(); }

    bool launch(const char* kernel, size_t n, const std::vector<Arg>& args) override {
        std::map<std::string, id<MTLComputePipelineState>>::iterator it = pso_.find(kernel);
        if (it == pso_.end() || n == 0) return false;
        @autoreleasepool {
            if (!enc_) {
                cb_ = [queue_ commandBuffer];
                if (!cb_) return false;
                enc_ = [cb_ computeCommandEncoder];
                if (!enc_) { cb_ = nil; return false; }
            }
            id<MTLComputePipelineState> pso = it->second;
            [enc_ setComputePipelineState:pso];
            for (size_t i = 0; i < args.size(); ++i) {
                const Arg& a = args[i];
                if (a.kind == Arg::MEM) { if (!a.mem.h) return false; [enc_ setBuffer:(__bridge id<MTLBuffer>)a.mem.h offset:0 atIndex:i]; }
                else if (a.kind == Arg::INT) [enc_ setBytes:&a.i length:sizeof(int) atIndex:i];
                else if (a.kind == Arg::UINT) [enc_ setBytes:&a.u length:sizeof(unsigned) atIndex:i];
                else [enc_ setBytes:&a.f length:sizeof(float) atIndex:i];
            }
            const unsigned count = (unsigned)n;
            [enc_ setBytes:&count length:sizeof(unsigned) atIndex:30];      // film_n
            NSUInteger tg = [pso maxTotalThreadsPerThreadgroup];
            if (tg > 256) tg = 256;
            [enc_ dispatchThreadgroups:MTLSizeMake((n + tg - 1) / tg, 1, 1) threadsPerThreadgroup:MTLSizeMake(tg, 1, 1)];
        }
        return true;
    }

private:
    bool finish() {
        if (!enc_) return true;
        bool ok = true;
        @autoreleasepool {
            [enc_ endEncoding];
            [cb_ commit];
            [cb_ waitUntilCompleted];
            ok = [cb_ status] == MTLCommandBufferStatusCompleted;
            enc_ = nil; cb_ = nil;
        }
        return ok;
    }

    id<MTLDevice> dev_ = nil;
    id<MTLCommandQueue> queue_ = nil;
    id<MTLLibrary> lib_ = nil;
    id<MTLCommandBuffer> cb_ = nil;
    id<MTLComputeCommandEncoder> enc_ = nil;
    std::map<std::string, id<MTLComputePipelineState>> pso_;
    std::string name_;
    bool hostMode_ = false;
};

} // namespace

std::unique_ptr<Device> createMetalDevice(const char* clSource, void* hostQueue, std::string& log) {
    std::unique_ptr<MetalDevice> d(new MetalDevice());
    if (!d->init(clSource, hostQueue, log)) return nullptr;
    return std::unique_ptr<Device>(d.release());
}

}} // namespace film::gpu
