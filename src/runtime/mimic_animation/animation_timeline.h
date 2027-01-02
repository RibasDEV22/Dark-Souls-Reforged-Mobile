#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include "runtime/hybrid_animation/action_handoff.h"
namespace dsr::network_animation {
// A failed try-lock is not an empty command slot: keep the last observed serial
// so temporary contention cannot make the same native command look new again.
constexpr bool NewNativeCommandSerial(bool readable,uint64_t serial,uint64_t previous){
    return readable&&serial!=previous;
}
// Capture canonical one-shot Play evidence for all resolved animation families.
// The consumer still requires an exact active, non-looping track and clock match.
constexpr bool NativeCommandIdentityCandidate(int id,int slot,int flag,int variant,uint64_t handle){
    return id>=0&&id<=0xffffff&&(slot==0||slot==14)&&flag==0&&variant==0&&
        int32_t(uint32_t(handle))==id&&uint32_t(handle>>32)==uint32_t(slot);
}
// Native clip clocks advance at the Play command's rate. A zero/unknown rate
// represents the engine default (1x), not a frozen clip.
constexpr int64_t NativeCommandElapsedMs(int64_t ageMs,int rateMilli){
    if(ageMs<0||ageMs>120000||rateMilli>4000)return -1;
    const int boundedRate=rateMilli>0?rateMilli:1000;
    return ageMs*boundedRate/1000;
}
// Native allocation keys are not reliable playback instance identities.
// A loop crossing its boundary or a recycled track must not restart a clip.
struct InstanceId {
    void ResetTracks() {
        actionId_=actionSlot_=actionRaw_=actionState_=loopId_=-1;
        actionToken_=loopToken_=0;actionTime_=0.f;leftAction_=false;
        // Preserve sequence across actor/map changes for remote deduplication.
    }
    int Observe(int id,int slot,int raw,int state,float time,bool loop,bool explicitCommand=false){
        if(id<0||slot<0||slot>28||state<0||!std::isfinite(time)||time<0.f)return -1;
        if(loop){
            leftAction_=true;
            if(id!=loopId_){loopId_=id;loopToken_=NextToken();}
            return loopToken_;
        }
        // A mirrored body/auxiliary slot may expose the same action at an
        // earlier blend time. Switching slots alone is not a new action.
        const bool restart=(leftAction_&&slot==actionSlot_&&state>=0&&state<3&&time>=0.f&&time<=.20f)||
            ((slot==actionSlot_||actionState_>=3||leftAction_)&&
            dsr::player_mimic::hybrid_animation::ActionRestart(state>=0&&state<3,
            actionState_>=3,slot==actionSlot_&&raw!=actionRaw_,leftAction_,actionTime_,time));
        leftAction_=false;
        const bool newAction=id!=actionId_||restart||explicitCommand;
        if(newAction)actionToken_=NextToken();
        if(newAction||slot==actionSlot_||time>=actionTime_){
            actionId_=id;actionSlot_=slot;actionRaw_=raw;actionState_=state;
            actionTime_=newAction?time:std::max(actionTime_,time);
        }
        return actionToken_;
    }
private:
    int NextToken() { return sequence_=sequence_==0x7fffffff?1:sequence_+1; }
    int sequence_=0,loopId_=-1,loopToken_=0;
    int actionId_=-1,actionSlot_=-1,actionToken_=0,actionRaw_=-1,actionState_=-1;
    float actionTime_=0;
    bool leftAction_=false;
};
// No artificial loop wrap and no non-loop rewind. Native playback owns endings.
inline float PhaseStep(float time,float duration,float error,bool loop,bool initial){
    if(!std::isfinite(time)||!std::isfinite(duration)||time<0.f||duration<=.001f||!std::isfinite(error)||std::abs(error)<.045f)return time;
    const float correction=initial&&error>0.f?std::min(error,.18f):
        std::clamp(error*.18f,loop?-.006f:0.f,.012f);
    if(time>=duration-.02f)return time;
    return std::clamp(time+correction,0.f,duration-.001f);
}
}
