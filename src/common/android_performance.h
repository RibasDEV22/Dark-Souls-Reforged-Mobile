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
#include <android/api-level.h>
#include <jni.h>
#include <chrono>
#include <condition_variable>
#include <thread>
#include <array>
#include "common/performance_policy.h"
#include "common/log.h"
#include "common/platform.h"
#endif

namespace dsr::performance {
#ifdef __ANDROID__
// Only long-lived workers which directly participate in frame completion.
// Their IDs are removed on exit; the session is recreated when the group changes.
inline std::atomic<int32_t> recorder_tid{0}, copy_tid{0};
struct FrameWorkerRegistration {
    std::atomic<int32_t>& slot;
    int32_t tid;
    explicit FrameWorkerRegistration(bool recorder)
        : slot(recorder?recorder_tid:copy_tid),tid(static_cast<int32_t>(gettid())) {
        slot.store(tid,std::memory_order_release);
    }
    ~FrameWorkerRegistration(){int32_t expected=tid;slot.compare_exchange_strong(expected,0);}
};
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
    int32_t tid = 0, recorder = 0, copy = 0;
    int64_t budget = 0;
    std::atomic<bool> unavailable{false};
    bool symbolsMissing() const { return !manager || !create || !close || !target || !report; }

    template<class T> T symbol(const char* name) {
        return library ? reinterpret_cast<T>(dlsym(library, name)) : nullptr;
    }
    void reset() {
        if (session) close(session);
        session = nullptr;
        tid = recorder = copy = 0;
        budget = 0;
    }
};
// Process-lifetime storage: native guest threads may outlive the Activity.
inline HintSession& hints() {
    static auto* state = new HintSession;
    return *state;
}
// Both NDK and Java hint APIs can perform Binder calls. Keep both on a host
// worker, with one latest-sample slot; never wait for the service in a frame.
inline void resetNativeHints();
inline void reportNativeHints(int32_t tid,int32_t recorder,int32_t copy,int64_t work_ns,int64_t target_ns);
struct JavaHints {
    using Clock = std::chrono::steady_clock;
    struct Sample { int32_t tid = 0, recorder = 0, copy = 0; int64_t work = 0, target = 0; Clock::time_point at{}; };
    std::atomic<bool> active{false};
    std::mutex mutex;
    std::condition_variable cv;
    std::thread worker;
    bool stopping = false, pending = false, reset_pending = false, native_path=false;
    Sample latest;
    JavaVM* vm = nullptr;
    jobject bridge = nullptr;
    jmethodID report_method = nullptr, reset_method = nullptr;

    void start(JNIEnv* env, jobject activity) {
        if (!env || !activity || android_get_device_api_level() < 31 || worker.joinable()) return;
        native_path=!hints().symbolsMissing();
        if(!native_path) {
        jclass cls = env->GetObjectClass(activity);
        jmethodID factory = cls ? env->GetMethodID(cls, "createAndroidHintFallback", "()Ljava/lang/Object;") : nullptr;
        jobject local = nullptr;
        if (factory && !env->ExceptionCheck()) local = env->CallObjectMethod(activity, factory);
        if (env->ExceptionCheck()) env->ExceptionClear();
        if (cls) env->DeleteLocalRef(cls);
        if (!local) return;
        cls = env->GetObjectClass(local);
        report_method = cls ? env->GetMethodID(cls, "report", "(IIIJJ)V") : nullptr;
        if (!env->ExceptionCheck() && cls) reset_method = env->GetMethodID(cls, "reset", "()V");
        if (!env->ExceptionCheck() && report_method && reset_method &&
            env->GetJavaVM(&vm) == JNI_OK) bridge = env->NewGlobalRef(local);
        if (env->ExceptionCheck()) env->ExceptionClear();
        if (cls) env->DeleteLocalRef(cls);
        env->DeleteLocalRef(local);
        if (!bridge) return;
        }
        stopping = pending = reset_pending = false;
        active.store(true, std::memory_order_release);
        worker = std::thread([this] {
            JNIEnv* e = nullptr;
            if (!native_path && vm->AttachCurrentThread(&e, nullptr) != JNI_OK) {
                active.store(false, std::memory_order_release);
                return;
            }
            for (;;) {
                Sample sample;
                bool reset = false, send = false;
                {
                    std::unique_lock<std::mutex> lock(mutex);
                    cv.wait(lock, [this]{ return stopping || pending || reset_pending; });
                    if (stopping) break;
                    reset = reset_pending;
                    send = pending;
                    sample = latest;
                    reset_pending = pending = false;
                }
                if (reset) {
                    if(native_path) resetNativeHints();
                    else {e->CallVoidMethod(bridge, reset_method);if(e->ExceptionCheck())e->ExceptionClear();}
                }
                if (send && !platform::IsPaused() &&
                    Clock::now() - sample.at <= std::chrono::milliseconds(250)) {
                    if(native_path) reportNativeHints(sample.tid,sample.recorder,sample.copy,sample.work,sample.target);
                    else {
                        e->CallVoidMethod(bridge, report_method, jint(sample.tid), jint(sample.recorder), jint(sample.copy),
                                          jlong(sample.work), jlong(sample.target));
                        if(e->ExceptionCheck())e->ExceptionClear();
                    }
                }
            }
            if(native_path) resetNativeHints();
            else {
                e->CallVoidMethod(bridge, reset_method);
                if(e->ExceptionCheck())e->ExceptionClear();
                vm->DetachCurrentThread();
            }
        });
    }
    void submit(int64_t work, int64_t target) {
        if (!active.load(std::memory_order_acquire)) return;
        {
            std::unique_lock<std::mutex> lock(mutex,std::try_to_lock);
            if (!lock.owns_lock() || stopping || platform::IsPaused()) return;
            latest = {static_cast<int32_t>(gettid()), recorder_tid.load(std::memory_order_acquire),
                      copy_tid.load(std::memory_order_acquire), work, target, Clock::now()};
            pending = true;
        }
        cv.notify_one();
    }
    void reset() {
        if (!active.load(std::memory_order_acquire)) return;
        {
            std::lock_guard<std::mutex> lock(mutex);
            pending = false;
            reset_pending = true;
        }
        cv.notify_one();
    }
    void stop(JNIEnv* env) {
        active.store(false, std::memory_order_release);
        {
            std::lock_guard<std::mutex> lock(mutex);
            stopping = true;
            pending = false;
        }
        cv.notify_one();
        if (worker.joinable()) worker.join();
        if (bridge && env) env->DeleteGlobalRef(bridge);
        bridge = nullptr;
    }
};
inline JavaHints& javaHints() {
    static auto* state = new JavaHints;
    return *state;
}
inline void initializeJavaFallback(JNIEnv* env, jobject activity) { javaHints().start(env, activity); }
inline void shutdownJavaFallback(JNIEnv* env) { javaHints().stop(env); }
inline void suspend() { javaHints().reset(); }
inline void resetNativeHints() {
    auto& h = hints();
    std::lock_guard<std::mutex> lock(h.mutex);
    h.reset();
    h.unavailable.store(h.symbolsMissing(), std::memory_order_relaxed);
}
inline void frame(int64_t work_ns,int64_t target_ns) {
    if(target_ns<=0 || !ValidWork(work_ns) || platform::IsPaused()) return;
    javaHints().submit(work_ns,target_ns);
}
inline void reportNativeHints(int32_t tid,int32_t recorder,int32_t copy,int64_t work_ns,int64_t target_ns) {
    auto& h = hints();
    if (h.unavailable.load(std::memory_order_relaxed)) return;
    std::lock_guard<std::mutex> lock(h.mutex);
    if (platform::IsPaused() || h.unavailable.load(std::memory_order_relaxed)) return;
    if (h.symbolsMissing()) {
        h.unavailable = true;
        return;
    }
    if(tid<=0) return;
    if (h.session && (h.tid != tid || h.recorder != recorder || h.copy != copy)) h.reset();
    if (!h.session) {
        auto* manager = h.manager();
        std::array<int32_t,3> threads{tid,0,0};
        size_t count=1;
        if(recorder>0 && recorder!=tid)threads[count++]=recorder;
        if(copy>0 && copy!=tid && copy!=recorder)threads[count++]=copy;
        h.session = manager ? h.create(manager, threads.data(), count, target_ns) : nullptr;
        // A vendor may reject a multi-thread session. Keep the proven single-thread path.
        if(!h.session && manager && count>1) {
            h.session=h.create(manager,&tid,1,target_ns);
            count=1;
        }
        if (!h.session) { h.unavailable = true; return; }
        h.tid = tid;
        h.recorder=recorder; h.copy=copy;
        h.budget = target_ns;
        LOGI("adpf", "performance hint session active on render thread %d (group=%zu)", int(tid),count);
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
struct FrameWorkerRegistration { explicit FrameWorkerRegistration(bool) {} };
inline void suspend() {}
inline void frame(int64_t, int64_t) {}
#endif
}  // namespace dsr::performance
