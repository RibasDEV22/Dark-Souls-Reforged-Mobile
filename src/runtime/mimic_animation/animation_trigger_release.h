#pragma once
#include <cmath>
namespace dsr::network_animation {
enum class TriggerReleaseDecision { Keep, Forget, Stop };
// Source completion is independent of the destination's live ownership.
// A native source may hold its last frame without publishing state >= 3.
constexpr bool SourceTriggerEnded(int elapsed,int duration,int state){
    return state>=3||(elapsed>=0&&duration>35&&elapsed>=duration-35);
}
static_assert(SourceTriggerEnded(995,1000,2));
static_assert(SourceTriggerEnded(100,1000,3));
static_assert(!SourceTriggerEnded(500,1000,2));
static_assert(!SourceTriggerEnded(0,0,2));
// Destination clocks can reach their terminal frame without changing state.
// Keep the tolerance tight: never treat a running loop or an invalid clock
// as elapsed, and do not retire an action merely because its lease expired.
inline bool NativeTriggerEnded(float time,float duration,int state,bool loop,bool sourceHandoff=false){
    return state>=3||(!loop&&state>=1&&std::isfinite(time)&&std::isfinite(duration)&&
        duration>.035f&&duration<=120.f&&time>=0.f&&time>=duration-(sourceHandoff&&duration>=.25f?.035f:.005f)&&time<=duration+.25f);
}
// A completed matching one-shot may retain its final blend pose until an
// explicit native stop. Never infer completion from a missing/pending track.
constexpr TriggerReleaseDecision TriggerRelease(bool owned,bool sameRequest,bool pending,
                                               bool resolved,int state,bool loop,bool expired,bool terminalClock=false){
    using D=TriggerReleaseDecision;
    if(!owned||!sameRequest)return D::Forget;
    if(pending)return D::Keep;
    if(resolved&&(state>=3||(!loop&&terminalClock)))return D::Stop;
    if(resolved&&loop&&expired)return D::Stop;
    // Preserve the prior bounded ledger lifetime for unresolved tracks,
    // but never stop a native clip on timeout alone.
    if(!resolved&&expired)return D::Forget;
    return D::Keep;
}
using ReleaseDecision=TriggerReleaseDecision;
static_assert(TriggerRelease(true,true,false,true,3,false,false)==ReleaseDecision::Stop);
static_assert(TriggerRelease(true,true,false,true,2,false,true)==ReleaseDecision::Keep);
static_assert(TriggerRelease(true,true,false,true,2,false,false,true)==ReleaseDecision::Stop);
static_assert(TriggerRelease(true,true,true,true,2,false,false,true)==ReleaseDecision::Keep);
static_assert(TriggerRelease(true,true,false,false,2,false,false,true)==ReleaseDecision::Keep);
static_assert(TriggerRelease(true,false,false,true,2,false,false,true)==ReleaseDecision::Forget);
static_assert(TriggerRelease(true,true,false,true,2,true,false,true)==ReleaseDecision::Keep);
static_assert(TriggerRelease(true,true,true,true,3,false,true)==ReleaseDecision::Keep);
static_assert(TriggerRelease(true,true,false,false,3,false,true)==ReleaseDecision::Forget);
static_assert(TriggerRelease(true,true,false,false,3,false,false)==ReleaseDecision::Keep);
static_assert(TriggerRelease(true,true,false,true,1,true,true)==ReleaseDecision::Stop);
static_assert(TriggerRelease(true,false,false,true,3,false,false)==ReleaseDecision::Forget);
static_assert(TriggerRelease(false,true,false,true,3,false,false)==ReleaseDecision::Forget);
} // namespace dsr::network_animation
