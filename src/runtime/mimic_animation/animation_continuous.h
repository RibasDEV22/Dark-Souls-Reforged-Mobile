#pragma once
#include <algorithm>
#include <array>
#include <cstddef>
#include <cmath>
#include <cstdint>
namespace dsr::network_animation {
// Transport accepts snapshots for 1200 ms; animation must still recover
// persistent states on the 500 ms health-channel fallback. Never use this
// extended window to start an old one-shot.
constexpr bool PlaybackSampleUsable(int64_t ageMs){return ageMs>=0&&ageMs<=1200;}
constexpr bool ActionSampleUsable(int64_t ageMs){return ageMs>=0&&ageMs<=300;}
// A consumer call with a zero or unusable delta does not advance animation time.
// Treat only steps accepted by both native and manual graph paths as real ticks.
inline bool UsableGraphStep(float step){return std::isfinite(step)&&step>0.f&&step<=2.f;}
constexpr bool ExplicitSlotRepeat(int mask,int slot){return mask>=0&&slot>=0&&slot<=28&&(static_cast<uint32_t>(mask)&(1u<<slot));}
constexpr int SourceHandoffRepeatSlot(int selected,int canonical,int selectedId,
                                      int canonicalId,int previousRequest,int repeatMask){
    const auto eligible=[&](int slot,int id){
        return id>=0&&id!=previousRequest&&ExplicitSlotRepeat(repeatMask,slot);
    };
    if(eligible(selected,selectedId))return selected;
    if(eligible(canonical,canonicalId))return canonical;
    return -1;
}
// Locomotion is a persistent behavior even if the transient raw-slot
// repeat bit is cleared while the engine rebuilds its clip.
constexpr bool LocomotionRepeat(int id,int slot,int locomotion){
    return id>=0&&slot==0&&id==locomotion;
}
constexpr bool RecoverPersistentLoop(bool live,bool pendingOrAllocated,int64_t missingMs){
    // Require a longer confirmed absence before re-submitting a bool.
    // Brief native timeline gaps and track recycling must not restart loops.
    return !live&&missingMs>= (pendingOrAllocated?1100:700);
}
constexpr int64_t PersistentLoopRecoveryDelayMs(bool baseLayer,bool pendingOrAllocated){
    // The base body layer is the visible fallback for the whole replica.
    // Recover it sooner after a confirmed empty track, but keep the longer
    // allocation grace when native playback is still pending/unresolved.
    return pendingOrAllocated?1100:(baseLayer?420:700);
}
constexpr bool RecoverPersistentLoopForLayer(bool live,bool pendingOrAllocated,
                                             int64_t missingMs,bool baseLayer){
    return !live&&missingMs>=PersistentLoopRecoveryDelayMs(baseLayer,pendingOrAllocated);
}
constexpr int64_t PersistentLoopRetryDelayMs(bool baseLayer){
    return baseLayer?450:750;
}
// A missing-track timer belongs to one exact continuous request. Never carry
// elapsed absence across a different clip or slot.
constexpr bool SameMissingLoopTarget(int ownedId,int ownedSlot,int requestedId,int requestedSlot){
    return requestedId>=0&&requestedSlot>=0&&requestedSlot<=28&&
        ownedId==requestedId&&ownedSlot==requestedSlot;
}
// The lease ends with the accepted snapshot, not an arbitrary 400 ms
// interval shorter than the reliable 500 ms fallback channel.
constexpr int64_t PlaybackLeaseRemaining(int64_t ageMs){
    return PlaybackSampleUsable(ageMs)?1200-ageMs:0;
}
// Completion evidence is allowed throughout the playback lease, but this
// wider window must never be used to start or replay a one-shot.
constexpr bool PlaybackCompletionEvidenceUsable(int64_t ageMs){
    return PlaybackSampleUsable(ageMs);
}
// A one-shot handle is repaired only while its exact request and resolved
// native track still belong to an active, non-looping action.
constexpr bool RepairActionBinding(bool owned,bool sameRequest,bool pending,
                                   bool resolved,int state,bool loop){
    return owned&&sameRequest&&!pending&&resolved&&state>=1&&state<3&&!loop;
}
constexpr int ActionControllerOffset(int slot,int sourceLayer){
    if(slot==0)return 0x78;
    if(slot==14)return 0x70;
    return sourceLayer==0?0x78:sourceLayer==1?0x70:-1;
}
template<size_t N>
constexpr bool HasRequestedAnimation(const std::array<int32_t,N>& slots){
    for(const auto id:slots)if(id>=0)return true;
    return false;
}
constexpr bool RepeatLayer(int id,int raw,int locomotion,int slot,int mask,bool lower){
    if(id<0||slot<0||slot>28)return false;
    return (lower&&LocomotionRepeat(id,slot,locomotion)&&
            (raw<0||raw==id))||
           (ExplicitSlotRepeat(mask,slot)&&raw>=0&&
            (id==raw||(lower&&slot==0&&raw==locomotion)));
}
constexpr bool CanRetireFromAbsence(bool fresh,bool absent){return fresh&&absent;}
// Retries are driven by destination track state, never by cached key alone.
struct LoopWatch {
    int key=-1;
    int64_t since=-1;
    bool Observe(int id,bool live,bool pending,int64_t now,bool baseLayer=false){
        if(id!=key||live||now<since){key=id;since=-1;}
        if(live||id<0)return false;
        if(since<0)since=now;
        return RecoverPersistentLoopForLayer(false,pending,now-since,baseLayer);
    }
    void Reset(){key=-1;since=-1;}
};
// Do not combine the previous resolved timeline with an incompatible queued
// request. Resolved variants are accepted after the native consumer settles.
constexpr bool ConsistentPendingTrack(bool pending,int request,bool requestLoop,int resolved,bool trackLoop){
    return !pending||(request>=0&&request==resolved&&requestLoop==trackLoop);
}
// A different resolved clip is acceptable only when its identity is
// corroborated by the source layer and the destination request.
constexpr bool ConfirmedRepeatTrack(int expected,int resolved,int actual,bool requestMatches,bool repeating,bool active){
    return expected>=0&&actual>=0&&requestMatches&&repeating&&active&&
        (actual==expected||(resolved>=0&&actual==resolved));
}
constexpr bool ReprocessContinuous(bool newSnapshot,uint32_t previousMask,uint32_t currentMask){
    return newSnapshot||(previousMask&~currentMask)!=0;
}
struct StableSlot {
    int candidate=-2,observations=0;
    bool Observe(int id){
        if(candidate!=id){candidate=id;observations=1;}
        else observations=std::min(3,observations+1);
        return observations>=(id<0?3:2);
    }
};
// The requested native key stays stable across resolved locomotion variants.
// Apply this only after the caller has positively classified a persistent state.
constexpr int PersistentKey(int resolved,int requested,bool repeatRequested){
    return repeatRequested&&requested>=0?requested:resolved;
}
constexpr bool PersistentTrackMatches(int expected,int requested,int resolved,int actual,bool ownsRequest,bool clockAvailable){
    return actual>=0&&(actual==expected||(ownsRequest&&requested==expected&&
        (actual==resolved||!clockAvailable)));
}
// The upper body can own a repeating pose independently of locomotion.
constexpr bool IndependentUpperRepeat(int lowerRequest,int upperRequest,int repeatMask){
    return upperRequest>=0&&upperRequest!=lowerRequest&&repeatMask>=0&&
        (static_cast<unsigned>(repeatMask)&(1u<<14))!=0;
}
constexpr bool PreferResolvedGripClip(int grip,int resolved,int requested,bool timed,bool loop){
    return (grip==2||grip==3)&&timed&&loop&&resolved>=0&&resolved!=requested;
}
// Grace follows the actual local native cadence rather than waiting 250ms
// after a single remote tick. Never request two manual updates for one tick.
constexpr int NativeTickGraceMs(int intervalMs){
    // Until this peer has supplied two native ticks its cadence is unknown.
    // Use a conservative fallback rather than borrowing the local player's rate.
    // Once measured, wait three full periods of this peer's own native graph;
    // do not cap slow peers at 200ms or manual recovery can race a healthy tick.
    return intervalMs<4||intervalMs>300?200:std::clamp(intervalMs*3,50,900);
}
// Ignore implausible intervals and smooth per-peer cadence so manual graph
// recovery waits for three observed native periods, not three local periods.
constexpr int BlendNativeTickInterval(int previousMs,int observedMs){
    if(observedMs<4||observedMs>300)return previousMs>=4&&previousMs<=300?previousMs:0;
    const int previous=previousMs>=4&&previousMs<=300?previousMs:0;
    return previous?((previous*3+observedMs+2)/4):observedMs;
}
constexpr bool IsManualGraphTick(uintptr_t consumedSlots,uintptr_t manualSlots){
    return consumedSlots!=0&&consumedSlots==manualSlots;
}
enum class ManualTickReadiness : uint8_t {
    Ready,
    NoSourceTick,
    SourceTickAlreadyUsed,
    NativeTickRecent
};
constexpr ManualTickReadiness ManualTickGate(int64_t now,int64_t lastRemote,int intervalMs,
                                              uint64_t localTick,uint64_t lastManualTick){
    if(localTick==0)return ManualTickReadiness::NoSourceTick;
    if(localTick==lastManualTick)return ManualTickReadiness::SourceTickAlreadyUsed;
    if(lastRemote>0&&now-lastRemote<NativeTickGraceMs(intervalMs))
        return ManualTickReadiness::NativeTickRecent;
    return ManualTickReadiness::Ready;
}
constexpr bool NeedsManualTick(int64_t now,int64_t lastRemote,int intervalMs,
                               uint64_t localTick,uint64_t lastManualTick){
    return ManualTickGate(now,lastRemote,intervalMs,localTick,lastManualTick)==ManualTickReadiness::Ready;
}
// Protect only confirmed, currently owned base-layer requests; never
// infer ownership from a historical trigger ID or an unverified track.
constexpr bool ProtectLiveRequest(bool owned,bool sameRequest,bool pending,bool live){
    return owned&&sameRequest&&(pending||live);
}
// A timed non-loop is an action unless an explicit repeat request for the
// very same clip (or known lower locomotion) proves otherwise.
constexpr bool ExplicitRepeat(int id,int raw,int locomotion,int slot,int mask,bool lower){
    return slot>=0&&slot<=28&&raw>=0&&mask>=0&&
        (static_cast<unsigned>(mask)&(1u<<slot))&&
        (id==raw||(lower&&locomotion>=0&&(id==locomotion||raw==locomotion)));
}
constexpr bool PairBodySlots(bool sourcePair,bool upperIndependent,bool upperTrigger){
    return sourcePair&&!upperIndependent&&!upperTrigger;
}
// A one-shot owns its native request across snapshots, not just while the
// sender still advertises the action. Unresolved tracks get a bounded grace.
constexpr bool ActionOwnsSlot(bool tracked,bool requestMatches,bool pending,
                              bool resolved,bool finished,bool repeating,bool beforeDeadline){
    if(!tracked||!requestMatches)return false;
    if(pending||!resolved)return beforeDeadline;
    if(finished)return false;
    return !repeating||beforeDeadline;
}
constexpr uint32_t SlotBit(int slot){return slot>=0&&slot<=28?1u<<slot:0u;}
constexpr bool LoopBlocked(uint32_t actionMask,int slot){return (actionMask&SlotBit(slot))!=0;}
constexpr bool RetireOldLoop(int oldSlot,int newSlot,int otherSlot,bool oldLoop){
    return oldLoop&&oldSlot>=0&&oldSlot<=28&&oldSlot!=newSlot&&oldSlot!=otherSlot;
}
// Only advance a verified repeating clip that is demonstrably running slow.
// Do not rewind, wrap, jump triggers, or correct a harmless fixed phase offset.
inline float SlowLoopAdvance(float time,float duration,float error,float remoteRate,float sourceRate){
    if(!std::isfinite(time)||!std::isfinite(duration)||!std::isfinite(error)||
       !std::isfinite(remoteRate)||!std::isfinite(sourceRate)||sourceRate<=.05f||
       remoteRate<0.f||remoteRate>=sourceRate*.8f||error<.09f||
       error>.35f||time>=duration-.03f)return time;
    return std::min(time+std::min(error*.15f,.018f),duration-.02f);
}
// Keep the slow-loop detector deterministic so native timeline recovery
// can be tested independently from engine memory and render-thread timing.
struct LoopProgressObservation {
    float measuredRate=-1.f;
    unsigned slowSamples=0;
    bool skip=false;
};
inline LoopProgressObservation ObserveLoopProgress(bool sameClock,float previousTime,
        float currentTime,float duration,float sourceRate,float dt,unsigned previousSlowSamples){
    LoopProgressObservation result{};
    result.slowSamples=previousSlowSamples;
    // Preserve the old sub-8ms behavior: retain the prior observation so
    // high-refresh displays can accumulate a measurable interval.
    if(sameClock&&dt>=0.f&&dt<.008f){result.skip=true;return result;}
    if(sameClock&&dt>=.008f&&dt<=.12f){
        float delta=currentTime-previousTime;
        // A backward jump is a wrap only when the clock crossed the
        // actual end-to-start boundary. Other rewinds are resets/discontinuities.
        if(delta<-.05f&&previousTime>duration*.75f&&currentTime<duration*.25f)delta+=duration;
        if(delta>=0.f)result.measuredRate=delta/dt;
    }
    result.slowSamples=result.measuredRate>=0.f&&result.measuredRate<sourceRate*.8f?
        std::min(previousSlowSamples+1,3u):0u;
    return result;
}
// Small corrections compensate only measured missing native advancement.
// Never push a looping clock into its wrap boundary; let native consume it.
inline float MissingLoopProgress(float time,float duration,float sourceRate,float measured,float dt){
    if(!std::isfinite(time)||!std::isfinite(duration)||!std::isfinite(sourceRate)||
       !std::isfinite(measured)||!std::isfinite(dt)||time<0.f||duration<=.035f||
       sourceRate<=.05f||sourceRate>4.f||measured<0.f||measured>=sourceRate*.8f||
       dt<.008f||dt>.12f||time>=duration-.035f)return time;
    const float next=time+std::min((sourceRate-measured)*dt,.018f);
    return std::max(time,std::min(next,duration-.035f));
}
// A stale track index is not proof of an allocated native track.
constexpr bool UnresolvedTrackMayBeLive(bool loop,bool keyInRange,bool verifiedTrack){
    return keyInRange&&(!loop||verifiedTrack);
}
}
