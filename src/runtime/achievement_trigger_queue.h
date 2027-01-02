#pragma once

#include <array>
#include <mutex>
#include <vector>

namespace dsr {

// A bounded bridge from the guest's trophy request to the Android UI.
// One notification per original ID per running game; no synthetic unlock state or save writes.
class AchievementTriggerQueue {
public:
    static constexpr int kCount = 41;

    bool Record(int id) {
        if (id < 0 || id >= kCount) return false;
        std::lock_guard<std::mutex> lock(mutex_);
        if (seen_[id] || size_ == pending_.size()) return false;
        seen_[id] = true;
        pending_[(head_ + size_) % pending_.size()] = id;
        ++size_;
        return true;
    }

    std::vector<int> Drain() {
        std::lock_guard<std::mutex> lock(mutex_);
        std::vector<int> out;
        out.reserve(size_);
        for (size_t i = 0; i < size_; ++i)
            out.push_back(pending_[(head_ + i) % pending_.size()]);
        head_ = (head_ + size_) % pending_.size();
        size_ = 0;
        return out;
    }

    void Reset() {
        std::lock_guard<std::mutex> lock(mutex_);
        seen_.fill(false);
        head_ = size_ = 0;
    }

private:
    std::mutex mutex_;
    std::array<bool, kCount> seen_{};
    std::array<int, 64> pending_{};
    size_t head_ = 0, size_ = 0;
};

}  // namespace dsr
