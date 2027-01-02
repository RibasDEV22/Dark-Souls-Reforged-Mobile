#pragma once
#include <atomic>
#include <condition_variable>
#include <mutex>

namespace dsr::render_pause {
// Lifecycle and unsupported builds always use the existing hard pause.
enum class Mode { Running, Hard, Live };
constexpr Mode Resolve(bool background, bool hold, bool requested, bool authorized, bool ready) {
    if (background) return Mode::Hard;
    if (!hold) return Mode::Running;
    return requested && authorized && ready ? Mode::Live : Mode::Hard;
}
constexpr float SimulationStep(float physicalStep, bool paused) {
    return paused ? 0.0f : physicalStep;
}

// Only the guest frame thread writes the game's timestep. The UI publishes
// intent; a disabled limiter or a loading/movie transition can wait for
// release without changing the process-wide Android lifecycle pause.
class Request {
public:
    bool Active() const { return active_.load(std::memory_order_acquire); }
    void Set(bool active) {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            active_.store(active, std::memory_order_release);
        }
        if (!active) cv_.notify_all();
    }
    void WaitForRelease() {
        std::unique_lock<std::mutex> lock(mutex_);
        cv_.wait(lock, [this] { return !Active(); });
    }
private:
    std::atomic<bool> active_{false};
    std::mutex mutex_;
    std::condition_variable cv_;
};
}
