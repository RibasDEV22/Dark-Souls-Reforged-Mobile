#pragma once
#include <cstdint>
#include "runtime/hybrid_animation/critical_capture.h"
namespace dsr::player_mimic::animation {
struct CriticalObservation {
    int id=-1,slot=-1,token=-1;
    constexpr bool Valid()const{return hybrid_animation::CriticalClip(id)&&slot>=0&&slot<29&&token!=-1;}
    // Explicit pair evidence is validated against ThrowParam, not the
    // heuristic critical clip catalogue used for ordinary hit receipts.
    constexpr bool PairValid()const{return id>=0&&id<=0xffffff&&(slot==12||slot==28)&&token>=0;}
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
// The original ThrowNode controller uses complementary states for entry,
// continuation and escape (31:6e18, 31:6b80, 31:6b3c). A single state is
// never evidence of a paired action.
constexpr bool NativePairStates(unsigned a,unsigned b){
    return (a==1&&b==2)||(a==2&&b==1)||(a==3&&b==4)||(a==4&&b==3)||
           (a==5&&b==6)||(a==6&&b==5);
}
// Transport uses the sender's orientation (local, replica). Reverse it
// when comparing to an observed pair on the receiving device.
struct PairEvidence {
    int32_t param=-1,states=0;
    constexpr unsigned Local()const{return unsigned(states)&0xffu;}
    constexpr unsigned Remote()const{return (unsigned(states)>>8)&0xffu;}
    constexpr bool Valid()const{return param>=0&&states>0&&states<=0xffff&&NativePairStates(Local(),Remote());}
    constexpr bool Empty()const{return param==-1&&states==0;}
    constexpr bool operator==(const PairEvidence& b)const{return param==b.param&&states==b.states;}
};
constexpr bool PairFields(int damage,int id,int slot,PairEvidence pair){
    // Pair-only observations cannot carry HP damage. The ordinary hit
    // receipt remains independently validated and authoritative.
    return pair.Empty()?ValidPvpReaction(damage,id,slot):
        pair.Valid()&&damage==0&&((id==-1&&slot==-1)||
            (((pair.Local()==1&&pair.Remote()==2)||(pair.Local()==3&&pair.Remote()==4))&&
             id>=0&&id<=0xffffff&&(slot==12||slot==28)));
}
constexpr bool MirroredPair(PairEvidence sender,PairEvidence receiver){
    return sender.Valid()&&receiver.Valid()&&sender.param==receiver.param&&
        sender.Local()==receiver.Remote()&&sender.Remote()==receiver.Local();
}
// Native partner handles are local to the loaded character manager.
// Do not confuse the 14-bit index with a portable entity identity.
struct EntityPairSlot {
    uint32_t group=0xffffffffu,index=0xffffffffu;
    constexpr bool Valid()const{return group<29&&index<2048;}
};
constexpr EntityPairSlot DecodeEntityPairHandle(uint32_t handle){
    if(handle==0xffffffffu)return {};
    const EntityPairSlot slot{(handle>>14)&0x3fu,handle&0x3fffu};
    return slot.Valid()?slot:EntityPairSlot{};
}
constexpr bool NativePairIdentity(uint32_t aHandle,uint32_t bHandle,
                                  uint32_t aPartner,uint32_t bPartner,
                                  uint32_t aParam,uint32_t bParam){
    constexpr uint32_t invalid=0xffffffffu;
    return aHandle!=invalid&&bHandle!=invalid&&aHandle!=bHandle&&
           aPartner==bHandle&&bPartner==aHandle&&aParam!=invalid&&aParam==bParam;
}
constexpr bool ResolvedSpecialAction(int request,int clip,int state,bool loop,bool pending,float time,float duration){
    return request>=0&&request<=0xffffff&&request==clip&&state>=1&&state<3&&!loop&&!pending&&
        time>=0.f&&duration>0.f&&time<duration-.035f;
}
}
