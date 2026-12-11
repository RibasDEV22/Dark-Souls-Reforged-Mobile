#include "runtime/mimic_invasion.h"
#include "runtime/player_mimic.h"
#include "runtime/join_landing.h"
#include <cassert>
using namespace dsr::player_mimic;
using namespace invasion;
static_assert(EffectiveBody(Role::Offline,0)==0);
static_assert(EffectiveBody(Role::Host,8)==8);
static_assert(EffectiveBody(Role::Ally,0)==0);
static_assert(EffectiveBody(Role::Ally,8)==8);
static_assert(EffectiveBody(Role::Invader,0)==2);
static_assert(EffectiveBody(Role::Invader,8)==2);
static_assert(SourceBodyValid(0)&&SourceBodyValid(8)&&!SourceBodyValid(2));
static_assert(RecoverLocalBody(1,0)&&RecoverLocalBody(2,8));
static_assert(!RecoverLocalBody(0,8)&&!RecoverLocalBody(8,0));
static_assert(!RecoverLocalBody(2,2)&&!RecoverLocalBody(1,-1));
static_assert(!RecoverLocalBody(3,0)&&!RecoverLocalBody(99,8));
static_assert(!SessionRole(0)&&SessionRole(1)&&SessionRole(2)&&SessionRole(3)&&!SessionRole(4)&&!SessionRole(-1));
static_assert(kNetworkRoleFrameWords==kNetworkCombatFrameWords+kNetworkPeers+1);
static_assert(DecideHit(Role::Invader,Role::Offline,Target::Npc,true,false)==HitDecision::Block);
static_assert(DecideHit(Role::Invader,Role::Offline,Target::Npc,false,false)==HitDecision::Block);
static_assert(DecideHit(Role::Ally,Role::Offline,Target::Npc,true,false)==HitDecision::Authorize);
static_assert(DecideHit(Role::Host,Role::Offline,Target::Npc,false,false)==HitDecision::Native);
static_assert(DecideHit(Role::Invader,Role::Host,Target::Player,true,false)==HitDecision::Authorize);
static_assert(DecideHit(Role::Invader,Role::Host,Target::Player,false,true)==HitDecision::Authorize);
static_assert(DecideHit(Role::Invader,Role::Ally,Target::Player,true,false)==HitDecision::Authorize);
static_assert(DecideHit(Role::Ally,Role::Invader,Target::Player,false,true)==HitDecision::Authorize);
static_assert(DecideHit(Role::Host,Role::Invader,Target::Player,true,false)==HitDecision::Authorize);
static_assert(DecideHit(Role::Invader,Role::Ally,Target::Player,false,true)==HitDecision::Authorize);
static_assert(DecideHit(Role::Host,Role::Invader,Target::Player,false,true)==HitDecision::Authorize);
static_assert(DecideHit(Role::Ally,Role::Invader,Target::Player,true,false)==HitDecision::Authorize);
static_assert(DecideHit(Role::Invader,Role::Invader,Target::Player,true,false)==HitDecision::Block);
static_assert(DecideHit(Role::Invader,Role::Host,Target::Player,true,true)==HitDecision::Block);
static_assert(DecideHit(Role::Host,Role::Ally,Target::Player,true,false)==HitDecision::Native);
static_assert(DecideHit(Role::Invader,Role::Offline,Target::Other,true,false)==HitDecision::Native);
static_assert(!RestBlocked(Role::Offline,0,false));
static_assert(!RestBlocked(Role::Host,0,false));
static_assert(!RestBlocked(Role::Ally,0,false));
static_assert(RestBlocked(Role::Invader,0,false));
static_assert(RestBlocked(Role::Host,1,false));
static_assert(RestBlocked(Role::Ally,2,false));
static_assert(RestBlocked(Role::Offline,0,true));
static_assert(RestBody(0,true)==2&&RestBody(8,true)==2&&RestBody(1,true)==2);
static_assert(RestBody(0,false)==0&&RestBody(8,false)==8&&RestBody(2,false)==2);
// Cover every session role and the transition from several invaders to none.
// Roster count intentionally does not depend on the replica's map or freshness.
constexpr bool RestPolicyMatrix(){
    constexpr Role roles[]={Role::Offline,Role::Host,Role::Ally,Role::Invader};
    constexpr uint32_t bodies[]={0,1,2,8,99};
    constexpr bool offlineStates[]={false,true};
    for(Role role:roles){
        for(unsigned count=0;count<=7;++count){
            for(bool offline:offlineStates){
                const bool expected=role==Role::Invader||count!=0||offline;
                if(RestBlocked(role,count,offline)!=expected)return false;
                for(auto body:bodies)
                    if(RestBody(body,RestBlocked(role,count,offline))!=(expected?2u:body))return false;
            }
        }
    }
    return true;
}
static_assert(RestPolicyMatrix());
static_assert(DecideOfflineHit(Role::Offline,Role::Host,Target::Player,true,false)==HitDecision::Authorize);
static_assert(DecideOfflineHit(Role::Host,Role::Offline,Target::Player,false,true)==HitDecision::Authorize);
static_assert(DecideOfflineHit(Role::Invader,Role::Host,Target::Player,true,false)==HitDecision::Authorize);
static_assert(DecideOfflineHit(Role::Invader,Role::Offline,Target::Npc,true,false)==HitDecision::Block);
static_assert(DecideHit(Role::Host,Role::Ally,Target::Player,true,false)==HitDecision::Native);
static_assert(RecoverPlayerHit(true,false,100,100,30,0,0,0));
static_assert(!RecoverPlayerHit(true,true,100,100,30,0,0,0));
static_assert(!RecoverPlayerHit(true,false,100,80,30,0,0,0));
static_assert(!RecoverPlayerHit(true,false,100,100,30,1,0,0));
static_assert(!RecoverPlayerHit(true,false,100,100,30,0,1,0));
static_assert(!RecoverPlayerHit(true,false,100,100,30,0,0,1));
static_assert(!RecoverPlayerHit(false,false,100,100,30,0,0,0));
static_assert(!RecoverPlayerHit(true,false,100,100,0,0,0,0));
static_assert(LocalPhantomRequested(true,false,Role::Invader,Role::Invader,2));
static_assert(!LocalPhantomRequested(false,false,Role::Invader,Role::Invader,2));
static_assert(!LocalPhantomRequested(true,true,Role::Invader,Role::Invader,2));
static_assert(!LocalPhantomRequested(true,false,Role::Host,Role::Invader,2));
static_assert(!LocalPhantomRequested(true,false,Role::Ally,Role::Ally,2));
static_assert(!LocalPhantomRequested(true,false,Role::Invader,Role::Ally,2));
static_assert(!LocalPhantomRequested(true,false,Role::Invader,Role::Invader,0));
static_assert(!LocalPhantomRequested(true,false,Role::Invader,Role::Invader,1));
static_assert(!LocalPhantomRequested(true,false,Role::Invader,Role::Invader,3));
static_assert(!LocalPhantomRequested(true,false,Role::Invader,Role::Invader,4));
static_assert(!LocalPhantomRequested(true,false,Role::Invader,Role::Invader,5));
static_assert(BlackPhantomPalette(false)==3&&BlackPhantomPalette(true)==8);
static_assert(RenderHandleValid(0x80000000u)&&RenderHandleValid(0x81000123u)&&RenderHandleValid(0xfe000001u));
static_assert(!RenderHandleValid(0u)&&!RenderHandleValid(1u)&&!RenderHandleValid(0x7fffffffu)&&!RenderHandleValid(0xffffffffu));
constexpr bool StrengthLeaseTests(){
    RenderWordOverride r;
    if(r.Update(0,kFullPhantomStrength)!=kFullPhantomStrength)return false;
    if(r.Release(kFullPhantomStrength)!=0||r.owned)return false;
    if(r.Update(0x3f000000u,kFullPhantomStrength)!=kFullPhantomStrength)return false;
    if(r.Update(0x3e800000u,kFullPhantomStrength)!=kFullPhantomStrength)return false;
    return r.Release(kFullPhantomStrength)==0x3e800000u&&!r.owned;
}
static_assert(StrengthLeaseTests());
static_assert(GhostByte(0x80,1)==0x81&&GhostByte(0x81,0)==0x80);
constexpr bool RenderLeaseTests(){
    RenderOverride r;
    if(r.Update(0,3)!=3||r.Update(3,3)!=3||r.Release(3)!=0||r.owned)return false;
    if(r.Update(6,3)!=3||r.Update(3,8)!=8||r.Release(8)!=6)return false;
    if(r.Update(0,3)!=3||r.Update(2,3)!=3||r.Release(3)!=2)return false;
    if(r.Update(0,3)!=3||r.Release(7)!=7)return false;
    return r.Release(8)==8&&!r.owned;
}
static_assert(RenderLeaseTests());
int main(){
    using dsr::join_landing::AlreadyNearby;
    assert(AlreadyNearby({0,0,0,1},{0,0,0,1}));
    assert(AlreadyNearby({0,0,0,1},{3,1,4,1}));
    assert(!AlreadyNearby({0,0,0,1},{13,0,0,1}));
    assert(!AlreadyNearby({0,0,0,1},{0,4,0,1}));
    return 0;
}
