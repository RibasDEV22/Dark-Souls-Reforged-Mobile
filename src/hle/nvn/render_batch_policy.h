#pragma once
#include <array>
#include <cstdint>
#include <cstring>
#include <algorithm>
#include <limits>

namespace dsr::hle::nvn::render_batch {
// Vulkan supports up to 8 color views and one depth/stencil view here.
using FramebufferKey = std::array<uint64_t, 12>;
inline FramebufferKey MakeFramebufferKey(uint64_t pass, uint32_t w, uint32_t h,
                                        const uint64_t* views, uint32_t count) {
    FramebufferKey key{};
    key[0] = pass;
    key[1] = (uint64_t(w) << 32) | h;
    key[2] = count;
    for (uint32_t i = 0; i < count; ++i) key[3 + i] = views[i];
    return key;
}
inline bool UsesView(const FramebufferKey& key, uint64_t view) {
    for (uint32_t i = 0; i < key[2]; ++i)
        if (key[3 + i] == view) return true;
    return false;
}
// Full min/max scan for the normal renderer (restart values are kept,
// matching existing behavior). memcpy supports unaligned guest buffers.
template<class T>
inline bool IndexExtrema(const uint8_t* data,uint32_t count,uint32_t* lo,uint32_t* hi) {
    static_assert(sizeof(T)==2 || sizeof(T)==4);
    if(!data || !count || !lo || !hi) return false;
    T mn=std::numeric_limits<T>::max(),mx=0;
    for(uint32_t i=0;i<count;++i) {
        T v;std::memcpy(&v,data+size_t(i)*sizeof(T),sizeof(T));
        mn=std::min(mn,v);mx=std::max(mx,v);
    }
    *lo=mn;*hi=mx;return true;
}
template<class Fn>
inline void ForBindingRuns(uint32_t mask, Fn&& fn) {
    mask &= 0xffffu;
    while (mask) {
        const uint32_t first = __builtin_ctz(mask);
        uint32_t end = first + 1;
        while (end < 16 && (mask & (1u << end))) ++end;
        const uint32_t count = end - first;
        fn(first, count);
        mask &= ~(((1u << count) - 1u) << first);
    }
}
}
