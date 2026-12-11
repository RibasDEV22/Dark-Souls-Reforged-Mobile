#pragma once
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
// A completed matching one-shot may retain its final blend pose until an
// explicit native stop. Never infer completion from a missing/pending track.
constexpr TriggerReleaseDecision TriggerRelease(bool owned,bool sameRequest,bool pending,
                                               bool resolved,int state,bool loop,bool expired){
    using D=TriggerReleaseDecision;
    if(!owned||!sameRequest)return D::Forget;
    if(pending)return D::Keep;
    if(resolved&&state>=3)return D::Stop;
    if(resolved&&loop&&expired)return D::Stop;
    // Preserve the prior bounded ledger lifetime for unresolved tracks,
    // but never stop a native clip on timeout alone.
    if(!resolved&&expired)return D::Forget;
    return D::Keep;
}
using ReleaseDecision=TriggerReleaseDecision;
static_assert(TriggerRelease(true,true,false,true,3,false,false)==ReleaseDecision::Stop);
static_assert(TriggerRelease(true,true,false,true,2,false,true)==ReleaseDecision::Keep);
static_assert(TriggerRelease(true,true,true,true,3,false,true)==ReleaseDecision::Keep);
static_assert(TriggerRelease(true,true,false,false,3,false,true)==ReleaseDecision::Forget);
static_assert(TriggerRelease(true,true,false,false,3,false,false)==ReleaseDecision::Keep);
static_assert(TriggerRelease(true,true,false,true,1,true,true)==ReleaseDecision::Stop);
static_assert(TriggerRelease(true,false,false,true,3,false,false)==ReleaseDecision::Forget);
static_assert(TriggerRelease(false,true,false,true,3,false,false)==ReleaseDecision::Forget);
} // namespace dsr::network_animation
