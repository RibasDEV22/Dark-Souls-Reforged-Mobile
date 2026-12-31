#pragma once
#include "runtime/mimic_invasion.h"

namespace dsr::player_mimic::invasion::faction {
// Exact Switch 1.0.0 team relations: normal players 1/2/4 are
// non-hostile to one another; ordinary invader 3 opposes all three.
// Other native player invader classes 16..18 are normalized only for
// registered DSRM session actors, never for NPCs or unowned actors.
constexpr bool NormalTeam(int32_t team){return team==1||team==2||team==4;}
constexpr bool PhantomTeam(int32_t team){return team==3||team==16||team==17||team==18;}
constexpr bool PlayerTeam(int32_t team){return NormalTeam(team)||PhantomTeam(team);}
constexpr int32_t NormalBodyTeam(int32_t body){return body==0?1:body==8?4:-1;}
constexpr int32_t DesiredTeam(Role role,int32_t body,int32_t current,bool local){
    // Native protected/special/unknown classes are never overwritten.
    if(!PlayerTeam(current)||!SessionRole(int32_t(role)))return -1;
    if(role==Role::Invader){
        if(local?NormalBodyTeam(body)<0:body!=2)return -1;
        return 3;
    }
    if(local||NormalBodyTeam(body)<0)return -1;
    return NormalTeam(current)?current:NormalBodyTeam(body);
}
constexpr bool SessionReady(bool enabled,bool hosting,Role roster,Role admission,
                            int stage,bool admitted,bool defeated){
    if(!enabled||!SessionRole(int32_t(roster)))return false;
    if(hosting)return stage==0&&roster==Role::Host;
    return stage==2&&roster==admission&&
           (roster==Role::Ally||(roster==Role::Invader&&admitted&&!defeated));
}
struct TeamLease {
    int32_t baseline=-1,applied=-1;
    bool owned=false;
    constexpr int32_t Update(int32_t current,int32_t desired){
        if(!owned&&current==desired)return current;
        if(!owned||current!=applied)baseline=current;
        applied=desired;owned=true;return desired;
    }
    constexpr int32_t Release(int32_t current){
        const auto value=owned&&current==applied?baseline:current;
        *this={};return value;
    }
};
// Check the actual loaded matrices instead of relying solely on guessed
// enum values or applying a global faction-table rewrite.
constexpr bool NativeRelations(const uint8_t* attack,const uint8_t* hostile){
    constexpr int32_t teams[]={1,2,3,4};
    for(auto a:teams)for(auto b:teams){
        const bool expected=(a==3)!=(b==3);
        if(attack[a*19+b]!=uint8_t(expected)||hostile[a*19+b]!=uint8_t(expected))
            return false;
    }
    return true;
}
} // namespace dsr::player_mimic::invasion::faction
