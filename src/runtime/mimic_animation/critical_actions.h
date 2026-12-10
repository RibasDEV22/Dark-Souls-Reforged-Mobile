#pragma once
#include <cstdint>
#include "runtime/hybrid_animation/critical_capture.h"
namespace dsr::player_mimic::animation {
struct CriticalObservation {
    int id=-1,slot=-1,token=-1;
    constexpr bool Valid()const{return hybrid_animation::CriticalClip(id)&&slot>=0&&slot<29&&token!=-1;}
};
constexpr bool SameCritical(CriticalObservation a,CriticalObservation b){
    return a.Valid()&&b.Valid()&&a.id==b.id&&a.slot==b.slot&&a.token==b.token;
}
constexpr bool NewCritical(CriticalObservation before,CriticalObservation after){
    return after.Valid()&&!SameCritical(before,after);
}
constexpr bool ReactionFields(int id,int slot){
    return (id==-1&&slot==-1)||(hybrid_animation::CriticalClip(id)&&slot>=0&&slot<29);
}
// Evidence only, never permission to invoke an unverified local paired ABI.
constexpr bool ValidPvpReaction(int damage,int id,int slot){
    return damage>=0&&damage<=10000000&&ReactionFields(id,slot)&&(damage>0||id>=0);
}
struct CriticalMotionHold {
    CriticalObservation track{};
    int64_t until=0;
    bool Active(int64_t now)const{return track.Valid()&&now<until;}
    bool Update(CriticalObservation observed,int64_t now){
        if(!observed.Valid()){track={};until=0;return false;}
        if(!SameCritical(track,observed)){track=observed;until=now+3500;}
        return Active(now);
    }
};
constexpr bool ResolvedSpecialAction(int request,int clip,int state,bool loop,bool pending,float time,float duration){
    return request>=0&&request<=0xffffff&&request==clip&&state>=1&&state<3&&!loop&&!pending&&
        time>=0.f&&duration>0.f&&time<duration-.035f;
}
}
