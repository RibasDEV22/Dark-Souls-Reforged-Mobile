#pragma once
#include <cstdint>
namespace dsr::join_transition {
enum class Dispatch { Wait, Started, Retry };
enum class Entry { Wait, SameMap, CrossMap };
// Map identity, never distance, determines whether a guest needs a warp.
constexpr Entry Decide(uint32_t local,uint32_t host,bool fresh,bool live){
    if(!fresh||!live||!local||!host)return Entry::Wait;
    return local==host?Entry::SameMap:Entry::CrossMap;
}
constexpr bool Arrived(uint32_t local,uint32_t destination,bool gateIdle,bool loaderObserved,bool changedMap){
    return local!=0&&local==destination&&gateIdle&&(loaderObserved||changedMap);
}
constexpr bool CanSpawn(bool enabled,bool nativeBusy,bool liveLocal,bool fresh,uint32_t local,uint32_t remote){
    return enabled&&!nativeBusy&&liveLocal&&fresh&&local!=0&&local==remote;
}
// Never retry while any native transition is busy. The dispatcher may
// accept asynchronously; a loader hook is also positive evidence.
constexpr Dispatch Observe(bool pendingSeen,bool hookSeen,bool gateIdle,int64_t elapsedMs){
    if(pendingSeen||hookSeen)return Dispatch::Started;
    if(!gateIdle||elapsedMs<1500)return Dispatch::Wait;
    return Dispatch::Retry;
}
}
