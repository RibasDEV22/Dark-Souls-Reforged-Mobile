#pragma once
// Android performance hints are advisory, never a clock or thermal override.
// API 33+ native symbols are optional; older Android/host builds remain unchanged.
#include <cstdint>
#include <cstddef>
#ifdef __ANDROID__
#include <android/performance_hint.h>
#include <dlfcn.h>
#include <unistd.h>
#include <mutex>
#include <atomic>
#include "common/performance_policy.h"
#include "common/log.h"
#include "common/platform.h"
#endif

namespace dsr::performance {
#ifdef __ANDROID__
struct HintSession {
    void* library = dlopen("libandroid.so", RTLD_NOW | RTLD_LOCAL);
    using managerFn = APerformanceHintManager* (*)();
    managerFn manager = symbol<managerFn>("APerformanceHint_getManager");
    using createFn = APerformanceHintSession* (*)(APerformanceHintManager*, const int32_t*, size_t, int64_t);
    createFn create = symbol<createFn>("APerformanceHint_createSession");
    using closeFn = void (*)(APerformanceHintSession*);
    closeFn close = symbol<closeFn>("APerformanceHint_closeSession");
    using targetFn = int (*)(APerformanceHintSession*, int64_t);
    targetFn target = symbol<targetFn>("APerformanceHint_updateTargetWorkDuration");
    using reportFn = int (*)(APerformanceHintSession*, int64_t);
    reportFn report = symbol<reportFn>("APerformanceHint_reportActualWorkDuration");
    std::mutex mutex;
    APerformanceHintSession* session = nullptr;
    int32_t tid = 0;
    int64_t budget = 0;
    std::atomic<bool> unavailable{false};
    bool symbolsMissing() const { return !manager || !create || !close || !target || !report; }

    template<class T> T symbol(const char* name) {
        return library ? reinterpret_cast<T>(dlsym(library, name)) : nullptr;
    }
    void reset() {
        if (session) close(session);
        session = nullptr;
        tid = 0;
        budget = 0;
    }
};
// Process-lifetime storage: native guest threads may outlive the Activity.
inline HintSession& hints() {
    static auto* state = new HintSession;
    return *state;
}
inline void suspend() {
    auto& h = hints();
    std::lock_guard<std::mutex> lock(h.mutex);
    h.reset();
    h.unavailable.store(h.symbolsMissing(), std::memory_order_relaxed);
}
inline void frame(int64_t work_ns, int64_t target_ns) {
    // Skip first frames, movies, pauses and loading discontinuities; no fake samples.
    if (target_ns <= 0 || !ValidWork(work_ns) || platform::IsPaused()) return;
    auto& h = hints();
    if (h.unavailable.load(std::memory_order_relaxed)) return;
    std::lock_guard<std::mutex> lock(h.mutex);
    if (platform::IsPaused() || h.unavailable.load(std::memory_order_relaxed)) return;
    if (h.symbolsMissing()) {
        h.unavailable = true;
        return;
    }
    const int32_t tid = static_cast<int32_t>(gettid());
    if (h.session && h.tid != tid) h.reset();
    if (!h.session) {
        auto* manager = h.manager();
        h.session = manager ? h.create(manager, &tid, 1, target_ns) : nullptr;
        if (!h.session) { h.unavailable = true; return; }
        h.tid = tid;
        h.budget = target_ns;
        LOGI("adpf", "performance hint session active on render thread %d", int(tid));
    }
    if (h.budget != target_ns) {
        if (h.target(h.session, target_ns) != 0) {
            h.reset(); h.unavailable = true; return;
        }
        h.budget = target_ns;
    }
    if (h.report(h.session, work_ns) != 0) {
        h.reset(); h.unavailable = true;
    }
}
#else
inline void suspend() {}
inline void frame(int64_t, int64_t) {}
#endif
}  // namespace dsr::performance
