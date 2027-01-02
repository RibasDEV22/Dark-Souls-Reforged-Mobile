#include "runtime/mimic_invasion.h"
#include "runtime/mimic_impact.h"
#include "runtime/mimic_faction.h"
#include "runtime/player_mimic.h"
#include "runtime/join_landing.h"
#include <cassert>
#include <limits>
#include <cstring>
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
// Only validated online invaders are protected from native NPC contacts.
constexpr bool IncomingNpcPolicyMatrix(){
    constexpr Role roles[]={Role::Offline,Role::Host,Role::Ally,Role::Invader};
    for(auto role:roles)for(bool online:{false,true})for(bool npc:{false,true})for(bool valid:{false,true})
        if(BlockIncomingNpcHit(online,npc,role,valid)!=(online&&npc&&valid&&role==Role::Invader))return false;
    return true;
}
static_assert(IncomingNpcPolicyMatrix());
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
static_assert(RecoverLocalPairedPvpHit(true,true,false,1,false,100,100,30,0,0,0));
static_assert(!RecoverLocalPairedPvpHit(false,true,false,1,false,100,100,30,0,0,0));
static_assert(!RecoverLocalPairedPvpHit(true,false,false,1,false,100,100,30,0,0,0));
static_assert(!RecoverLocalPairedPvpHit(true,true,true,1,false,100,100,30,0,0,0));
static_assert(!RecoverLocalPairedPvpHit(true,true,false,0,false,100,100,30,0,0,0));
static_assert(!RecoverLocalPairedPvpHit(true,true,false,2,false,100,100,30,0,0,0));
static_assert(!RecoverLocalPairedPvpHit(true,true,false,1,true,100,100,30,0,0,0));
static_assert(!RecoverLocalPairedPvpHit(true,true,false,1,false,100,70,30,0,0,0));
static_assert(!RecoverLocalPairedPvpHit(true,true,false,1,false,100,100,30,0,1,0));
static_assert(RecoverLocalPvpHit(true,true,false,false,false,100,100,30,0,0,0));
static_assert(!RecoverLocalPvpHit(false,true,false,false,false,100,100,30,0,0,0));
static_assert(!RecoverLocalPvpHit(true,false,false,false,false,100,100,30,0,0,0));
static_assert(!RecoverLocalPvpHit(true,true,true,false,false,100,100,30,0,0,0));
static_assert(!RecoverLocalPvpHit(true,true,false,true,false,100,100,30,0,0,0));
static_assert(!RecoverLocalPvpHit(true,true,false,false,true,100,100,30,0,0,0));
static_assert(!RecoverLocalPvpHit(true,true,false,false,false,100,80,30,0,0,0));
static_assert(!RecoverLocalPvpHit(true,true,false,false,false,100,100,30,1,0,0));
static_assert(!RecoverLocalPvpHit(true,true,false,false,false,100,100,30,0,1,0));
static_assert(!RecoverLocalPvpHit(true,true,false,false,false,100,100,30,0,0,1));
static_assert(!RecoverLocalPvpHit(true,true,false,false,false,0,0,30,0,0,0));
static_assert(!RecoverLocalPvpHit(true,true,false,false,false,100,100,10000001,0,0,0));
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
// Canonical faction assignment does not change BodyType or native protected
// classes; both directions use the same original engine relationship.
static_assert(faction::DesiredTeam(Role::Invader,0,1,true)==3);
static_assert(faction::DesiredTeam(Role::Invader,8,4,true)==3);
static_assert(faction::DesiredTeam(Role::Invader,2,18,false)==3);
static_assert(faction::DesiredTeam(Role::Host,0,3,false)==1);
static_assert(faction::DesiredTeam(Role::Ally,8,16,false)==4);
static_assert(faction::DesiredTeam(Role::Ally,0,2,false)==2);
static_assert(faction::DesiredTeam(Role::Host,8,4,true)==-1);
static_assert(faction::DesiredTeam(Role::Offline,2,3,false)==-1);
static_assert(faction::DesiredTeam(Role::Invader,0,5,true)==-1);
static_assert(faction::DesiredTeam(Role::Invader,0,15,true)==-1);
static_assert(faction::DesiredTeam(Role::Invader,0,0,true)==-1);
static_assert(faction::DesiredTeam(Role::Invader,2,18,true)==-1);
static_assert(faction::DesiredTeam(Role::Invader,0,1,false)==-1);
static_assert(faction::SessionReady(true,true,Role::Host,Role::Offline,0,false,false));
static_assert(faction::SessionReady(true,false,Role::Ally,Role::Ally,2,false,false));
static_assert(faction::SessionReady(true,false,Role::Invader,Role::Invader,2,true,false));
static_assert(!faction::SessionReady(true,false,Role::Invader,Role::Invader,2,false,false));
static_assert(!faction::SessionReady(true,false,Role::Invader,Role::Ally,2,true,false));
static_assert(!faction::SessionReady(true,false,Role::Invader,Role::Invader,2,true,true));
static_assert(!faction::SessionReady(true,false,Role::Invader,Role::Invader,3,true,false));
static_assert(!faction::SessionReady(false,false,Role::Invader,Role::Invader,2,true,false));
constexpr bool NativeFactionLeaseTests(){
    faction::TeamLease lease;
    if(lease.Update(1,3)!=3||!lease.owned||lease.Release(3)!=1||lease.owned)return false;
    if(lease.Update(3,3)!=3||lease.owned||lease.Release(3)!=3)return false;
    if(lease.Update(1,3)!=3||lease.Update(4,3)!=3||lease.Release(3)!=4)return false;
    if(lease.Update(1,3)!=3||lease.Release(5)!=5||lease.owned)return false;
    if(lease.Update(18,3)!=3||lease.Release(3)!=18)return false;
    return !lease.owned;
}
static_assert(NativeFactionLeaseTests());
constexpr bool NativeFactionMatrixTests(){
    uint8_t attack[361]{},hostile[361]{};
    constexpr int teams[]={1,2,3,4};
    for(int a:teams)for(int b:teams)
        attack[a*19+b]=hostile[a*19+b]=uint8_t((a==3)!=(b==3));
    if(!faction::NativeRelations(attack,hostile))return false;
    hostile[3*19+1]=0;
    if(faction::NativeRelations(attack,hostile))return false;
    hostile[3*19+1]=1;attack[1*19+2]=1;
    return !faction::NativeRelations(attack,hostile);
}
static_assert(NativeFactionMatrixTests());
constexpr bool LocalImpactChangeTests(){
    using combat::impact::Change;
    return Change{100,70,100}.Valid()&&Change{100,70,100}.Loss()==30&&
        Change{100,70,100}.IntensityPermille()==300&&Change{20,0,100}.Terminal()&&
        Change{100,90,100}.Valid()&&Change{100,90,100}.Loss()==10&&
        Change{100,100,100}.Valid()&&!Change{100,100,100}.HasHpLoss()&&
        !Change{100,101,100}.Valid()&&
        !Change{101,50,100}.Valid()&&!Change{10,-1,100}.Valid()&&
        Change{10000000,0,10000000}.IntensityPermille()==1000;
}
static_assert(LocalImpactChangeTests());
void NativeImpactTests(){
    using namespace combat::impact;
    assert(CalculatedAmount(125.f)==125&&CalculatedAmount(42.9f)==42);
    assert(CalculatedAmount(0.f)==0&&CalculatedAmount(-1.f)==0&&CalculatedAmount(10000001.f)==0);
    assert(CalculatedAmount(std::numeric_limits<float>::quiet_NaN())==0);
    assert(CalculatedAmount(std::numeric_limits<float>::infinity())==0);
    // Regression: 125.0f has a very large integer bit representation.
    float calculated=125.f;int32_t raw=0;std::memcpy(&raw,&calculated,sizeof(raw));
    assert(raw>10000000&&CalculatedAmount(calculated)==125);
    assert(!ProtectedHp(1u,1u,false,false,false,false));
    assert(ProtectedHp(1u<<6,0,false,false,false,false));
    assert(ProtectedHp(0,1u<<18,false,false,false,false));
    assert(ProtectedHp(0,0,true,false,false,false));
    assert(ProtectedHp(0,0,false,true,false,false));
    assert(ProtectedHp(0,0,false,false,true,false));
    assert(ProtectedHp(0,0,false,false,false,true));
    assert(MissingStability(true,false,40,40,60,25)==15);
    assert(MissingStability(true,false,10,10,60,100)==-50);
    assert(MissingStability(true,false,40,15,60,25)==15);
    assert(MissingStability(true,true,40,40,60,25)==40);
    assert(MissingStability(false,false,40,40,60,25)==40);
    Feedback feedback{};feedback.Mark(Stage::Effects);feedback.Mark(Stage::Effects);feedback.Mark(Stage::Reaction);
    assert(feedback.Dispatched(Stage::Effects)&&feedback.Dispatched(Stage::Reaction)&&!feedback.Dispatched(Stage::Impulse));
    assert(!feedback.HasReactionTrack());
    feedback.reactionTrack=120200;feedback.reactionSlot=14;feedback.reactionToken=9;
    assert(feedback.HasReactionTrack());
    feedback.reactionSlot=29;assert(!feedback.HasReactionTrack());
}
void LocalImpactJournalTests(){
    using namespace combat::impact;
    Journal<2> queue{};
    Event hit{1,2,3,4,5,0,1,1,7,1,1000,Route::Ordinary,-1,{100,90,100}};
    assert(hit.Valid()&&hit.Fresh(1350)&&!hit.Fresh(1351)&&!hit.Fresh(999));
    assert(hit.ContactFits(650)&&!hit.ContactFits(649)&&!hit.ContactFits(1001));
    assert(!hit.CanRestorePair());
    assert(queue.Push(hit));
    hit.slot=1;hit.route=Route::Paired;hit.pairedParameter=17;
    assert(!hit.CanRestorePair());
    hit.visual={101,102,28,77,0};
    assert(!hit.CanRestorePair());
    hit.contactSerial=1;
    assert(hit.CanRestorePair()&&hit.visual.Matches(101,28,77));
    assert(!hit.visual.Matches(101,12,77)&&!hit.visual.Matches(101,28,78));
    auto terminal=hit;terminal.change.after=0;assert(!terminal.CanRestorePair());
    assert(queue.Push(hit)&&!queue.Push(hit));
    queue.RemoveSlot(0);
    auto batch=queue.Take();
    assert(batch.count==1&&batch.items[0].pairedParameter==17&&queue.count==0);
    assert(queue.Take().count==0);
    hit.pairedParameter=-1;assert(!queue.Push(hit));
    hit.route=Route::Ordinary;hit.recipient=hit.peer;assert(!queue.Push(hit));
}
int main(){
    NativeImpactTests();
    LocalImpactJournalTests();
    using dsr::join_landing::AlreadyNearby;
    assert(AlreadyNearby({0,0,0,1},{0,0,0,1}));
    assert(AlreadyNearby({0,0,0,1},{3,1,4,1}));
    assert(!AlreadyNearby({0,0,0,1},{13,0,0,1}));
    assert(!AlreadyNearby({0,0,0,1},{0,4,0,1}));
    return 0;
}
