#pragma once
#include <array>
#include <algorithm>
#include <cstdint>
#include "runtime/mimic_animation/action_events.h"
#include "runtime/hybrid_animation/critical_capture.h"

namespace dsr::player_mimic::combat::guard {
// All times are local steady-clock milliseconds. Source times describe
// animation phase, not a remotely supplied damage window.
inline constexpr int64_t kSampleMaxAge=800,kStallMs=450,kTailGraceMs=350,kObservationGapMs=150;
enum class Verdict { Allow, NoAction, NetworkExpired, Stalled, TrackMismatch, Replay, AwaitingEvidence, Count };
struct Source {
    int clip=-1,slot=-1,token=-1,elapsed=-1,duration=-1,state=-1,request=-1;
    constexpr bool Active()const{
        return slot>=0&&slot<29&&token>0&&elapsed>=0&&duration>0&&duration<=120000&&
            elapsed<duration&&(state==2||state==4)&&
            (network_animation::OrdinaryAttack(clip)||hybrid_animation::CriticalClip(clip));
    }
};
template<class Snapshot>
constexpr Source ReadSource(const Snapshot& s,int layer){
    const int id=layer==0?108:111,base=layer==0?113:118;
    const int slot=s[id+1];
    return {s[id],slot,s[base+4],s[base],s[base+1],s[base+3],slot>=0&&slot<29?s[8+slot]:-1};
}
constexpr bool NewerToken(int candidate,int previous){
    if(candidate<=0)return false;
    if(previous<=0)return true;
    constexpr int half=0x3fffffff;
    return candidate>previous?candidate-previous<=half:previous-candidate>half;
}
// The renderer may recover a missing timed action from the short journal.
// Use measured phase only, not the renderer's extrapolation: repeated
// publication of a journal record must not renew damage progress.
template<class Snapshot>
inline Source RecoverSource(const Snapshot& s,int layer,const network_animation::ActionBatch& actions,
                            int grip,int loopMask,int64_t age,Source previous){
    using namespace network_animation;
    const int base=layer==0?113:118;
    Source best{};
    int bestAge=0;
    if(s[base]>=0||s[base+4]>0)return best;
    for(size_t i=0;i<kActionEventCount;++i){
        const auto e=EventAt(actions,i);
        if(!ValidAction(e)||e[Layer]!=layer||age<0||age+e[Age]>kObservationGapMs||
           !MatchesRawAction(e,s,grip,age,loopMask>=0&&(uint32_t(loopMask)&(1u<<e[Slot]))))continue;
        if(previous.token>0&&e[Token]!=previous.token&&!NewerToken(e[Token],previous.token))continue;
        if(e[Token]==previous.token&&e[Time]<previous.elapsed)continue;
        if(best.token>0&&!NewerToken(e[Token],best.token)&&
           (e[Token]!=best.token||e[Age]>=bestAge))continue;
        best={e[Clip],e[Slot],e[Token],e[Time],e[Duration],4,e[Request]};
        bestAge=e[Age];
    }
    return best;
}
// A queued request is not itself a hit. An already resolved, matching
// non-loop clock remains usable while the same request is pending; a
// different queued clip or repeat must still wait for native evidence.
constexpr bool CoherentPendingAttack(bool pending,int request,bool requestLoop,int resolved,bool trackLoop){
    return !pending||(!requestLoop&&!trackLoop&&request>=0&&request==resolved);
}
struct Native {
    int clip=-1,token=-1,elapsed=-1,duration=-1,state=-1;
    uintptr_t clock=0;
    bool loop=false,pending=false;
    constexpr bool Active()const{
        return clock&&token>=0&&!loop&&!pending&&(state==1||state==2)&&
            elapsed>=0&&duration>0&&duration<=120000&&elapsed<duration;
    }
    constexpr bool SameInstance(const Native& other)const{
        return clock&&clock==other.clock&&token==other.token&&clip==other.clip;
    }
};
// One source occurrence may own one native clock in each layer. A duplicate
// packet, native replay, or frozen timeline cannot extend its damage lease.
// No contact count or synthetic hit cooldown: the engine still owns multihit.
struct Window {
    Source source{};
    Native native{},previousNative{},rejectedNative{};
    int64_t sampleAt=-1,sourceProgress=-1,nativeProgress=-1,expires=-1;
    int64_t lastInputAt=-1,sourceGap=-1,nativeGap=-1;
    bool present=false,closed=false;
    Verdict stopReason=Verdict::NoAction;
    constexpr Verdict Stop(Verdict reason){closed=true;stopReason=reason;return reason;}

    constexpr void ObserveSource(Source s,int64_t sampled,int64_t now,bool rawLoop=false){
        if(sampled<0||sampled>now||sampled<=lastInputAt)return;
        lastInputAt=sampled;
        if(s.token<=0){
            if(source.token<=0||closed)return;
            present=false;
            // A positive conflicting clip or a resolved loop/end is not
            // an observation gap. Never rearm that occurrence.
            if(rawLoop||(s.clip>=0&&s.clip!=source.clip)||(s.state>=0&&s.state!=2&&s.state!=4)||
               (s.request>=0&&source.request>=0&&s.request!=source.request)){
                Stop(Verdict::NoAction);return;
            }
            if(sourceGap<0){sourceGap=sampled;if(native.clock&&nativeGap<0)nativeGap=now;}
            if(sampled-sourceGap>kObservationGapMs)Stop(Verdict::NoAction);
            return;
        }
        if(s.token!=source.token){
            if(!NewerToken(s.token,source.token))return;
            const auto old=native.clock?native:previousNative;
            const auto rejected=rejectedNative;
            *this={};
            previousNative=old;rejectedNative=rejected;
            source=s;lastInputAt=sampleAt=sourceProgress=sampled;
            present=s.Active()&&!rawLoop;closed=!present;
            expires=present?sampled+int64_t(s.duration)-s.elapsed+kTailGraceMs:sampled;
            return;
        }
        if(sampled==sampleAt)return; // repeated frame, not new evidence
        if(sampled-sampleAt>kSampleMaxAge){sampleAt=sampled;Stop(Verdict::NetworkExpired);return;}
        sampleAt=sampled;
        if(rawLoop||!s.Active()||s.clip!=source.clip||s.elapsed+100<source.elapsed){
            present=false;Stop(Verdict::NoAction);return;
        }
        if(closed)return;
        if(sampled-sourceProgress>kStallMs){Stop(Verdict::Stalled);return;}
        if(sampled>expires){Stop(Verdict::NetworkExpired);return;}
        if(sourceGap>=0){
            if(sampled-sourceGap>kObservationGapMs||now-sourceGap>kObservationGapMs||
               sampled-sourceProgress>kStallMs||sampled>expires){
                Stop(Verdict::NoAction);return;
            }
            // Receiving the same occurrence again is insufficient: it must
            // have advanced. Missing packets do not renew the lease.
            if(s.elapsed<source.elapsed+5)return;
            sourceGap=-1;
        }
        present=true;
        if(s.elapsed>=source.elapsed+5){
            sourceProgress=sampled;
            expires=sampled+std::max(0,s.duration-s.elapsed)+kTailGraceMs;
            source.elapsed=s.elapsed;
        }
        source.slot=s.slot;source.request=s.request;
    }

    constexpr Verdict Check(Native observed,int64_t now){
        if(closed)return stopReason;
        if(source.token<=0)return Verdict::NoAction;
        if(now<sampleAt||now-sampleAt>kSampleMaxAge||now>expires){
            return Stop(Verdict::NetworkExpired);
        }
        if(now<sourceProgress||now-sourceProgress>kStallMs){
            return Stop(Verdict::Stalled);
        }
        if(native.clock&&(now<nativeProgress||now-nativeProgress>kStallMs))
            return Stop(Verdict::Stalled);
        if(sourceGap>=0&&now-sourceGap>kObservationGapMs)return Stop(Verdict::NoAction);
        if(nativeGap>=0&&now-nativeGap>kObservationGapMs)return Stop(Verdict::TrackMismatch);
        if(observed.pending||!observed.clock){
            if(native.clock&&nativeGap<0)nativeGap=now;
            return Verdict::AwaitingEvidence;
        }
        if(!observed.Active()||observed.clip!=source.clip){
            // A track never observed in this occurrence may still be starting.
            // Once owned, leaving it retires this occurrence permanently.
            if(native.clock)return Stop(Verdict::TrackMismatch);
            return Verdict::TrackMismatch;
        }
        if(!present)return Verdict::AwaitingEvidence;
        if(!native.clock){
            // A new source token must not adopt the preceding native attack
            // if the same allocation continues without a real restart.
            const auto continued=[&](const Native& old){
                return observed.SameInstance(old)&&
                    !(observed.elapsed<=200&&old.elapsed-observed.elapsed>=120);
            };
            if(continued(previousNative)||continued(rejectedNative))
                return Verdict::Replay;
            native=observed;nativeProgress=now;return Verdict::Allow;
        }
        if(!observed.SameInstance(native)||observed.elapsed+100<native.elapsed){
            rejectedNative=observed;
            return Stop(Verdict::Replay);
        }
        if(nativeGap>=0){
            if(observed.elapsed<native.elapsed+5)return Verdict::AwaitingEvidence;
            nativeGap=-1;
        }
        if(observed.elapsed>=native.elapsed+5){
            native=observed;nativeProgress=now;
        }
        if(now<nativeProgress||now-nativeProgress>kStallMs){
            return Stop(Verdict::Stalled);
        }
        return Verdict::Allow;
    }
};
} // namespace dsr::player_mimic::combat::guard
