#pragma once
#include <cmath>
#include <cstdint>
namespace dsr::network_animation {
enum class TriggerReleaseDecision { Keep, Forget, Stop };
// Source completion is independent of the destination's live ownership.
// A native source may hold its last frame without publishing state >= 3.
constexpr bool SourceTriggerEnded(int elapsed,int duration,int state){
    return state>=3||(elapsed>=0&&duration>35&&elapsed>=duration-35);
}
// Completion may be inferred from a delayed but still accepted playback
// sample. This is release-only evidence: it must never authorize a new action.
constexpr bool SourceTriggerEndedAt(int elapsed,int duration,int state,int rate,int64_t ageMs){
    if(state>=3)return true;
    if(elapsed<0||duration<=35||ageMs<0||ageMs>1200)return false;
    const int boundedRate=rate>=0&&rate<=4000?(rate>1000?1000:rate):1000;
    const int64_t predicted=int64_t(elapsed)+ageMs*boundedRate/1000;
    return predicted>=int64_t(duration)-35;
}
static_assert(SourceTriggerEnded(995,1000,2));
static_assert(SourceTriggerEnded(100,1000,3));
static_assert(!SourceTriggerEnded(500,1000,2));
static_assert(!SourceTriggerEnded(0,0,2));
// Late snapshots (including retrying the exact same packet) must not
// start a one-shot whose source window has already elapsed. Use the
// measured source rate when available; never extrapolate faster than 1x.
constexpr int64_t SourceElapsedAt(int elapsed,int rate,int64_t ageMs){
    const int boundedRate=rate>=0&&rate<=4000?(rate>1000?1000:rate):1000;
    return int64_t(elapsed)+(ageMs>=0&&ageMs<=300?ageMs*boundedRate/1000:0);
}
// Initial one-shot alignment uses the measured source rate (up to 4x), unlike
// release/replay freshness checks which deliberately extrapolate at no more
// than 1x. Invalid rates fall back to normal playback speed.
constexpr int64_t TriggerPhaseAt(int elapsed,int rate,int64_t ageMs){
    if(elapsed<0||ageMs<0||ageMs>300||rate>4000)return -1;
    const int boundedRate=rate<0?1000:rate;
    return int64_t(elapsed)+ageMs*boundedRate/1000;
}
static_assert(TriggerPhaseAt(250,1000,50)==300);
static_assert(TriggerPhaseAt(250,2000,50)==350);
static_assert(TriggerPhaseAt(250,-1,50)==300);
static_assert(TriggerPhaseAt(250,1000,301)==-1);
static_assert(TriggerPhaseAt(-1,1000,50)==-1);
constexpr bool SourceActionOpen(int elapsed,int duration,int state,int rate,int64_t ageMs){
    return ageMs>=0&&ageMs<=300&&elapsed>=0&&duration>35&&duration<=120000&&
        state>=0&&state<3&&SourceElapsedAt(elapsed,rate,ageMs)<duration-35;
}
// An explicit, different repeating source request can hand the layer back
// to locomotion once the old timed action no longer owns that source layer.
// Same-ID repeats and a still-open replacement action are never handoffs.
constexpr bool SourceContinuousHandoff(int requestedClip,int repeatedClip,
                                       bool explicitRepeat,bool sourceActionStillOwns){
    return requestedClip>=0&&repeatedClip>=0&&repeatedClip!=requestedClip&&
        explicitRepeat&&!sourceActionStillOwns;
}
// Observe a real, same-allocation clock after the source has relinquished
// the action. A lease deadline alone cannot prove a stranded pose.
struct TriggerProgress {
    int token=-1;
    float time=-1.f;
    int64_t since=-1,last=-1;
    void Reset(){*this={};}
    bool Observe(int observed,float at,int64_t now){
        if(observed<0||now<0||!std::isfinite(at)||at<0.f){Reset();return false;}
        if(token!=observed||since<0||now<last||now-last>150||
           std::fabs(at-time)>=.002f){
            token=observed;time=at;since=last=now;return false;
        }
        last=now;
        return now-since>=200;
    }
};
// A resolved one-shot may be retired as stranded only after its source has
// handed the layer to a replacement and the exact destination clock stopped.
// A deadline by itself is never enough to abandon a running action.
inline bool StrandedTriggerEligible(bool owned,bool sameRequest,bool pending,
                                    bool resolved,int state,bool loop,bool critical,
                                    bool sourceHandoff,bool expired,float duration,float time){
    return owned&&sameRequest&&!pending&&resolved&&state>=1&&state<3&&!loop&&
        !critical&&sourceHandoff&&expired&&std::isfinite(duration)&&
        duration>.035f&&duration<=120.f&&std::isfinite(time)&&time>=0.f&&
        time<=duration+.25f;
}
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
                                               bool resolved,int state,bool loop,bool expired,bool terminalClock=false,bool abandonedClock=false){
    using D=TriggerReleaseDecision;
    if(!owned||!sameRequest)return D::Forget;
    if(pending)return D::Keep;
    if(resolved&&(state>=3||(!loop&&terminalClock)))return D::Stop;
    if(resolved&&expired&&(loop||(abandonedClock&&state>=1&&state<3)))return D::Stop;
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
