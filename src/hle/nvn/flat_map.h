#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

// Fixed-allocation open-addressing map with generation-based Clear() and bounded incremental retention.
template <typename V>
class FlatMap {
public:
    explicit FlatMap(size_t capacity = 1024) { Rehash(capacity); }

    V* Find(uint64_t key) {
        const size_t start = Index(key);
        for (size_t probe = 0; probe < slots_.size(); ++probe) {
            Slot& slot = slots_[(start + probe) & mask_];
            if (slot.gen != gen_) return nullptr;
            if (!slot.deleted && slot.key == key) return &slot.val;
        }
        return nullptr;
    }

    V& Insert(uint64_t key, const V& value) {
        if (V* existing = Find(key)) { *existing = value; return *existing; }
        const size_t capacity = slots_.size();
        size_t first_deleted = capacity, first_empty = capacity;
        const size_t start = Index(key);
        for (size_t probe = 0; probe < capacity; ++probe) {
            const size_t index = (start + probe) & mask_;
            Slot& slot = slots_[index];
            if (slot.gen != gen_) { first_empty = index; break; }
            if (slot.deleted && first_deleted == capacity) first_deleted = index;
        }
        if (first_deleted != capacity) {
            Slot& dst = slots_[first_deleted];
            dst.key = key; dst.val = value; dst.deleted = false;
            --tombstones_; ++count_;
            return dst.val;
        }
        if (first_empty == capacity || (used_ + 1) * 2 > capacity) {
            const bool compact = tombstones_ && count_ + 1 <= capacity / 2;
            Rehash(compact ? capacity : capacity * 2);
            return Insert(key, value);
        }
        Slot& dst = slots_[first_empty];
        dst.gen = gen_; dst.key = key; dst.val = value; dst.deleted = false;
        ++count_; ++used_;
        return dst.val;
    }

    void Clear() {
        if (!count_ && !used_) { retain_cursor_ = 0; return; }
        count_ = used_ = tombstones_ = retain_cursor_ = 0;
        if (++gen_ == 0) {
            for (Slot& slot : slots_) { slot.gen = 0; slot.deleted = false; }
            gen_ = 1;
        }
    }
    size_t size() const { return count_; }
    size_t capacity() const { return slots_.size(); }

    template <typename F>
    bool RetainStep(F keep, size_t budget, size_t* examined = nullptr) {
        if (slots_.empty()) {
            if (examined) *examined = 0;
            return true;
        }
        const size_t start = retain_cursor_;
        const size_t end = retain_cursor_ + std::min(slots_.size() - retain_cursor_, budget);
        for (; retain_cursor_ < end; ++retain_cursor_) {
            Slot& slot = slots_[retain_cursor_];
            if (slot.gen == gen_ && !slot.deleted && !keep(slot.val)) {
                slot.deleted = true; --count_; ++tombstones_;
            }
        }
        if (examined) *examined = retain_cursor_ - start;
        if (retain_cursor_ != slots_.size()) return false;
        retain_cursor_ = 0;
        return true;
    }

private:
    struct Slot { uint64_t key = 0; uint32_t gen = 0; V val{}; bool deleted = false; };
    std::vector<Slot> slots_;
    size_t mask_ = 0, count_ = 0, used_ = 0, tombstones_ = 0, retain_cursor_ = 0;
    int shift_ = 64;
    uint32_t gen_ = 1;

    size_t Index(uint64_t key) const {
        return size_t((key * 0x9E3779B97F4A7C15ull) >> shift_) & mask_;
    }
    void Rehash(size_t capacity) {
        if (capacity < 2) capacity = 2;
        size_t rounded = 1;
        while (rounded < capacity) rounded <<= 1;
        std::vector<Slot> old; old.swap(slots_);
        const uint32_t old_gen = gen_;
        slots_.assign(rounded, Slot{});
        mask_ = rounded - 1;
        shift_ = 64 - __builtin_ctzll(rounded);
        gen_ = 1;
        count_ = used_ = tombstones_ = retain_cursor_ = 0;
        for (const Slot& slot : old)
            if (slot.gen == old_gen && !slot.deleted) Insert(slot.key, slot.val);
    }
};
