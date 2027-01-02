#pragma once
// A tiny fork-join pool for CPU-heavy work on the render thread (BC -> ETC2/RGBA8 texture conversion).
// From pull request #13 (fernanfez00).
// Run() returns once every task has run; the calling thread helps. Workers are not pinned to the cores the
// caller may be pinned to: they may use every CPU, so the efficiency cores take part too.
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <climits>
#include <cstddef>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>

#if defined(__linux__)
#include <sched.h>
#include <unistd.h>
#endif

namespace dsr::hle::nvn {

class WorkPool {
public:
    static WorkPool& Get() {
        static WorkPool* p = new WorkPool();  // never destroyed: workers are detached
        return *p;
    }

    // Runs fn(0) .. fn(count - 1) on the pool and the calling thread; returns when all are done.
    void Run(size_t count, const std::function<void(size_t)>& fn) {
        if (count == 0) return;
        std::lock_guard<std::mutex> one_at_a_time(run_m_);
        // A single task has no parallel work; avoid creating the entire pool.
        if (count == 1) {
            fn(0);
            return;
        }
        // Grow only to the parallelism this batch can use.
        // A tiny first conversion must not permanently create six idle threads.
        EnsureStarted(count - 1);
        if (workers_ == 0) {
            for (size_t i = 0; i < count; i++) fn(i);
            return;
        }
        auto b = std::make_shared<Batch>();
        b->fn = &fn;
        b->count = count;
        // Small batches retain single-task stealing. Larger batches amortize the
        // shared atomic cursor without giving slow cores a large fixed partition.
        b->chunk = std::clamp(count / (size_t(workers_ + 1) * 8), size_t(1), size_t(16));
        {
            std::lock_guard<std::mutex> lk(m_);
            batch_ = b;
            gen_++;
        }
        // The caller also works. Small batches need at most count-1 helpers.
        const size_t helpers = std::min(count - 1, size_t(workers_));
        if (helpers == size_t(workers_)) cv_.notify_all();
        else for (size_t i = 0; i < helpers; ++i) cv_.notify_one();
        Help(*b);
        std::unique_lock<std::mutex> lk(done_m_);
        done_cv_.wait(lk, [&] { return b->done.load(std::memory_order_acquire) == b->count; });
    }

    int Workers() {
        std::lock_guard<std::mutex> lk(run_m_);
        EnsureStarted(MaxWorkers());
        return workers_;
    }

private:
    struct Batch {
        const std::function<void(size_t)>* fn = nullptr;
        size_t count = 0;
        size_t chunk = 1;
        alignas(64) std::atomic<size_t> next{0};
        alignas(64) std::atomic<size_t> done{0};
    };

    void Help(Batch& b) {
        size_t completed = 0;
        for (;;) {
            const size_t first = b.next.fetch_add(b.chunk, std::memory_order_relaxed);
            if (first >= b.count) break;
            const size_t n = std::min(b.chunk, b.count - first);
            for (size_t i = 0; i < n; ++i) (*b.fn)(first + i);
            completed += n;
        }
        // Publish once per participant rather than once per converted tile.
        // The acq_rel RMW chain publishes all the preceding task writes to Run().
        if (completed && b.done.fetch_add(completed, std::memory_order_acq_rel) + completed == b.count) {
            std::lock_guard<std::mutex> lk(done_m_);
            done_cv_.notify_one();
        }
    }

    static int MaxWorkers() {
        const unsigned hw = std::thread::hardware_concurrency();
        int maximum = hw > 1 ? int(std::min(hw - 1, 6u)) : 0;
#ifdef DSR_POOL_FORCE_WORKERS  // tests only
        maximum = DSR_POOL_FORCE_WORKERS;
#endif
        return std::max(0, maximum);
    }

    void EnsureStarted(size_t requested) {
        const int target = std::min<int>(MaxWorkers(),
            requested > size_t(INT_MAX) ? INT_MAX : int(requested));
        while (workers_ < target) {
            // Detached workers retain the pool's existing process-lifetime model.
            std::thread([this] { WorkerMain(); }).detach();
            ++workers_;
        }
    }

    void WorkerMain() {
#if defined(__linux__)
        cpu_set_t all;
        CPU_ZERO(&all);
        const long n = sysconf(_SC_NPROCESSORS_CONF);
        for (long c = 0; c < n && c < CPU_SETSIZE; c++) CPU_SET(c, &all);
        sched_setaffinity(0, sizeof(all), &all);  // best effort
#endif
        uint64_t seen = 0;
        for (;;) {
            std::shared_ptr<Batch> b;
            {
                std::unique_lock<std::mutex> lk(m_);
                cv_.wait(lk, [&] { return gen_ != seen; });
                seen = gen_;
                b = batch_;
            }
            if (b) Help(*b);
        }
    }

    std::mutex run_m_;
    std::mutex m_;
    std::condition_variable cv_;
    std::mutex done_m_;
    std::condition_variable done_cv_;
    std::shared_ptr<Batch> batch_;
    uint64_t gen_ = 0;
    int workers_ = 0;
};

}  // namespace dsr::hle::nvn
