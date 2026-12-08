#pragma once
#include <cstdint>
namespace dsr::join_transition {
enum class Dispatch { Wait, Started, Retry };
// Never retry while any native transition is busy. The dispatcher may
// accept asynchronously; a loader hook is also positive evidence.
constexpr Dispatch Observe(bool pendingSeen,bool hookSeen,bool gateIdle,int64_t elapsedMs){
    if(pendingSeen||hookSeen)return Dispatch::Started;
    if(!gateIdle||elapsedMs<1500)return Dispatch::Wait;
    return Dispatch::Retry;
}
}
