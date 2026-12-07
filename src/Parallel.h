// CoGem Pro - parallel-for on a persistent worker pool (std::thread, no dependencies)
#pragma once
#include <thread>
#include <vector>
#include <mutex>
#include <condition_variable>
#include <functional>
#include <algorithm>
#include <cstddef>
#include <cstdlib>

namespace film {

inline int& threadCountRef() { static int n = 0; return n; }   // 0 = automatic

// hardware threads, or the value of the environment variable OPENFILM_THREADS (lets users limit the CPU load)
inline int autoThreads() {
    const char* e = std::getenv("OPENFILM_THREADS");
    if (e) { int v = std::atoi(e); if (v > 0) return v; }
    unsigned h = std::thread::hardware_concurrency();
    return h ? (int)h : 1;
}

// number of chunks / threads the engine splits work into
inline int threadCount() {
    int n = threadCountRef();
    return n > 0 ? n : autoThreads();
}
inline void setThreadCount(int n) { threadCountRef() = n; }

namespace detail {

inline int& nestingDepth() { static thread_local int d = 0; return d; }

// Workers are created once and never joined: joining threads while a plug-in DLL is being unloaded can deadlock,
// so the pool is deliberately leaked (the OS reclaims it at process exit).
class Pool {
public:
    static Pool& get() { static Pool* p = new Pool(); return *p; }

    // runs f(0..tasks-1); the calling thread helps; returns when every task has finished
    void run(size_t tasks, const std::function<void(size_t)>& f) {
        std::lock_guard<std::mutex> job(jobMutex_);          // one parallel job at a time
        {
            std::lock_guard<std::mutex> l(m_);
            fn_ = &f; tasks_ = tasks; next_ = 0; done_ = 0;
        }
        cv_.notify_all();
        ++nestingDepth();
        for (;;) {
            size_t i;
            { std::lock_guard<std::mutex> l(m_); if (next_ >= tasks_) break; i = next_++; }
            f(i);
            { std::lock_guard<std::mutex> l(m_); if (++done_ == tasks_) cvDone_.notify_all(); }
        }
        --nestingDepth();
        std::unique_lock<std::mutex> l(m_);
        cvDone_.wait(l, [&] { return done_ == tasks_; });
    }

private:
    Pool() {
        const int h = autoThreads();
        const unsigned n = h > 1 ? (unsigned)(h - 1) : 0u;
        for (unsigned i = 0; i < n; ++i) std::thread([this] { loop(); }).detach();
    }
    void loop() {
        ++nestingDepth();                                     // tasks never start nested parallel jobs
        for (;;) {
            const std::function<void(size_t)>* f;
            size_t i;
            {
                std::unique_lock<std::mutex> l(m_);
                cv_.wait(l, [this] { return next_ < tasks_; });
                i = next_++; f = fn_;
            }
            (*f)(i);
            { std::lock_guard<std::mutex> l(m_); if (++done_ == tasks_) cvDone_.notify_all(); }
        }
    }

    std::mutex jobMutex_, m_;
    std::condition_variable cv_, cvDone_;
    const std::function<void(size_t)>* fn_ = nullptr;
    size_t tasks_ = 0, next_ = 0, done_ = 0;
};

} // namespace detail

// Calls f(begin, end) on disjoint sub-ranges of [0, n). Every index is visited exactly once, so results do not depend
// on the number of threads as long as iterations are independent.
template <class F>
inline void parallelFor(size_t n, F f, size_t minChunk = 4096) {
    if (n == 0) return;
    const size_t t = (size_t)threadCount();
    const size_t chunks = std::min(t, n / (minChunk ? minChunk : 1));
    if (chunks < 2 || detail::nestingDepth() > 0) { f((size_t)0, n); return; }
    const size_t per = (n + chunks - 1) / chunks;
    const size_t tasks = (n + per - 1) / per;
    detail::Pool::get().run(tasks, [&](size_t c) {
        const size_t b = c * per, e = std::min(n, b + per);
        f(b, e);
    });
}

} // namespace film
