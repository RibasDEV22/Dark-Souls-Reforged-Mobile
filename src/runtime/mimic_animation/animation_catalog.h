#pragma once
#include <array>
#include <atomic>
#include <mutex>
#include <cstdint>
#include <cstddef>
#include <unordered_set>
#include "common/log.h"
namespace dsr::player_mimic::animation::catalog {
// Process-local inventory, not an exhaustive asset archive.
inline constexpr std::size_t kLimit=4096;
inline std::unordered_set<int32_t> ids;
inline std::mutex mutex;
inline std::atomic<unsigned> distinct{0};
inline void Observe(const std::array<int32_t,29>& values){
    std::unique_lock lock(mutex,std::try_to_lock);
    if(!lock)return;
    for(std::size_t slot=0;slot<values.size();++slot){
        const auto id=values[slot];
        if(id<0||id>0xffffff||ids.size()>=kLimit)continue;
        if(!ids.insert(id).second)continue;
        distinct.store(unsigned(ids.size()),std::memory_order_relaxed);
        LOGI("AnimationCatalog","observed request id=%d slot=%zu",id,slot);
    }
}
}
