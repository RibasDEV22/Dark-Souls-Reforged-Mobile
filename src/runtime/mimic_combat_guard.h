#pragma once
#include <array>
#include <algorithm>
#include <cstdint>
#include "runtime/mimic_animation/action_events.h"
#include "runtime/hybrid_animation/critical_capture.h"

namespace dsr::player_mimic::combat::guard {
// All times are local steady-clock milliseconds. Source times describe
// animation phase, not a remotely supplied damage window.
inline constexpr int64_t kSampleMaxAge=800,kStallMs=450,kTailGraceMs=350;
enum class Verdict { Allow, NoAction, NetworkExpired, Stalled, TrackMismatch, Replay, Count };
struct Source {
    int clip=-1,slot=-1,token=-1,elapsed=-1,duration=-1,state=-1;
    constexpr bool Active()const{
        return slot>=0&&slot<29&&token>0&&elapsed>=0&&duration>0&&duration<=120000&&
            elapsed<duration&&(state==2||state==4)&&
            (network_animation::OrdinaryAttack(clip)||hybrid_animation::CriticalClip(clip));
    }
};
template<class Snapshot>
constexpr Source ReadSource(const Snapshot& s,int layer){
    const int id=layer==0?108:111,base=layer==0?113:118;
    return {s[id],s[id+1],s[base+4],s[base],s[base+1],s[base+3]};
}
constexpr bool NewerToken(int candidate,int previous){
    if(candidate<=0)return false;
    if(previous<=0)return true;
    constexpr int half=0x3fffffff;
    return candidate>previous?candidate-previous<=half:previous-candidate>half;
}
struct Native {
    int clip=-1,token=-1,elapsed=-1,duration=-1,state=-1;
    uintptr_t clock=0;
    bool loop=false;
    constexpr bool Active()const{
        return clock&&token>=0&&!loop&&(state==1||state==2)&&
            elapsed>=0&&duration>0&&elapsed<duration;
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
    bool present=false,closed=false;
    Verdict stopReason=Verdict::NoAction;
    constexpr Verdict Stop(Verdict reason){closed=true;stopReason=reason;return reason;}

    constexpr void ObserveSource(Source s,int64_t sampled,int64_t now){
        if(sampled<0||sampled>now||sampled<sampleAt)return;
        if(s.token<=0){sampleAt=sampled;present=false;if(source.token>0)Stop(Verdict::NoAction);return;}
        if(s.token!=source.token){
            if(!NewerToken(s.token,source.token))return;
            const auto old=native.clock?native:previousNative;
            const auto rejected=rejectedNative;
            *this={};
            previousNative=old;rejectedNative=rejected;
            source=s;sampleAt=sourceProgress=sampled;
            present=s.Active();closed=!present;
            expires=present?sampled+int64_t(s.duration)-s.elapsed+kTailGraceMs:sampled;
            return;
        }
        if(sampled==sampleAt)return; // repeated frame, not new evidence
        if(sampled-sampleAt>kSampleMaxAge){sampleAt=sampled;Stop(Verdict::NetworkExpired);return;}
        sampleAt=sampled;
        if(!s.Active()||s.clip!=source.clip||s.elapsed+100<source.elapsed){
            present=false;Stop(Verdict::NoAction);return;
        }
        if(closed)return;
        present=true;
        if(s.elapsed>=source.elapsed+5){
            sourceProgress=sampled;
            expires=sampled+std::max(0,s.duration-s.elapsed)+kTailGraceMs;
            source.elapsed=s.elapsed;
        }
        source.slot=s.slot;
    }

    constexpr Verdict Check(Native observed,int64_t now){
        if(closed)return stopReason;
        if(!present)return Verdict::NoAction;
        if(now<sampleAt||now-sampleAt>kSampleMaxAge||now>expires){
            return Stop(Verdict::NetworkExpired);
        }
        if(now<sourceProgress||now-sourceProgress>kStallMs){
            return Stop(Verdict::Stalled);
        }
        if(!observed.Active()||observed.clip!=source.clip){
            // A track never observed in this occurrence may still be starting.
            // Once owned, leaving it retires this occurrence permanently.
            if(native.clock)return Stop(Verdict::TrackMismatch);
            return Verdict::TrackMismatch;
        }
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
