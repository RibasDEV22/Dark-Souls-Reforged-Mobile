#pragma once
#include "runtime/mimic_animation/critical_actions.h"
namespace dsr::player_mimic::animation::pair_clip {
struct ClipPlan {
    int initiator=-1,recipient=-1;
    constexpr bool Valid()const{
        return initiator>=0&&initiator<=0xffffff&&recipient>=0&&recipient<=0xffffff;
    }
};
constexpr bool SpecialSlot(int slot){return slot==12||slot==28;}
constexpr bool EntryFromInitiator(PairEvidence pair){
    return pair.Valid()&&pair.Local()==1&&pair.Remote()==2;
}
// The native initiator resolver can change the weapon category and add
// 1000 for the alternate grip; neither rule identifies a pair alone.
constexpr bool InitiatorVariant(int source,int base){
    if(source<0||source>0xffffff||base<0||base>0xffffff)return false;
    return source%10000==base%10000||
           source%10000==(base+1000)%10000;
}
constexpr bool SourceFrame(ClipPlan plan,int id,int slot,int elapsed,int duration,int state,int token){
    return plan.Valid()&&SpecialSlot(slot)&&InitiatorVariant(id,plan.initiator)&&
           token>=0&&elapsed>=0&&elapsed<=900&&duration>0&&duration<=120000&&
           elapsed<=duration-100&&(state==2||state==4);
}
constexpr bool Corroborates(ClipPlan plan,PairEvidence pair,int reaction,int slot){
    return plan.Valid()&&EntryFromInitiator(pair)&&reaction==plan.recipient&&
           SpecialSlot(slot);
}
constexpr bool Fresh(int64_t age,int64_t limit){return age>=0&&age<=limit;}
}
