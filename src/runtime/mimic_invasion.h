#pragma once
#include <cstdint>
#include <atomic>
namespace dsr::player_mimic::invasion {
enum class Role : int32_t { Offline=0, Host=1, Ally=2, Invader=3 };
constexpr bool SessionRole(int32_t v){return v>=1 && v<=3;}
constexpr const char* Name(Role role){
    switch(role){
        case Role::Host:return "host";
        case Role::Ally:return "ally";
        case Role::Invader:return "invader";
        default:return "offline/legacy";
    }
}
inline std::atomic<Role> localRole{Role::Offline};
// The signaling roster is independent from runtime snapshot freshness.
constexpr bool RestBlocked(Role role, unsigned remoteInvaders, bool offlineInvader){
    return role==Role::Invader||remoteInvaders>0||offlineInvader;
}
constexpr uint32_t RestBody(uint32_t nativeBody,bool blocked){
    return blocked?2u:nativeBody; // native rest dispatcher rejects type 2
}
enum class Target { Other, Npc, Player };
enum class HitDecision { Native, Authorize, Block };
// NPC immunity is scoped to an admitted local invader or an owned online
// invader replica. Unknown actors, offline bots and environmental damage
// must retain native behavior.
constexpr bool BlockIncomingNpcHit(bool online, bool nativeNpc, Role victim, bool validated){
    return online&&nativeNpc&&victim==Role::Invader&&validated;
}
bool LocalInvaderProtectionActive();
constexpr HitDecision DecideHit(Role attacker, Role victim, Target target,
                                bool attackerReplica, bool victimReplica){
    if(target==Target::Npc)
        return attacker==Role::Invader?HitDecision::Block:
               attackerReplica?HitDecision::Authorize:HitDecision::Native;
    if(target!=Target::Player)return HitDecision::Native;
    const bool a=attacker==Role::Invader,b=victim==Role::Invader;
    if(!a&&!b)return HitDecision::Native;
    if(a==b||(attackerReplica&&victimReplica))return HitDecision::Block;
    return HitDecision::Authorize;
}
// An offline training bot is an independent opponent regardless of its
// cosmetic role. The session policy still governs real online participants.
constexpr HitDecision DecideOfflineHit(Role attacker,Role victim,Target target,
                                       bool attackerBot,bool victimBot){
    if(target==Target::Player&&attackerBot!=victimBot)return HitDecision::Authorize;
    return DecideHit(attacker,victim,target,attackerBot,victimBot);
}
// Only recover a calculated hit if the native application omitted its HP
// setter and no observed protection word is set. Never synthesize a contact.
constexpr bool RecoverPlayerHit(bool authorized,bool setterCalled,int32_t before,int32_t after,
                                int32_t damage,uint32_t hpFlags,uint32_t targetFlags,uint32_t worldFlags){
    return authorized&&!setterCalled&&before>0&&after==before&&damage>0&&damage<=10000000&&
           !hpFlags&&!targetFlags&&!worldFlags;
}
// Ordinary online recovery is limited to the actual local player in the
// synchronous, independently admitted contact. Paired hits use a separate gate.
constexpr bool RecoverLocalPvpHit(bool localOnline,bool scopedContact,bool visualOnly,bool paired,
                                  bool setterCalled,int32_t before,int32_t after,int32_t damage,
                                  uint32_t hpFlags,uint32_t targetFlags,uint32_t worldFlags){
    return localOnline&&scopedContact&&!visualOnly&&!paired&&
           RecoverPlayerHit(true,setterCalled,before,after,damage,hpFlags,targetFlags,worldFlags);
}
// A paired callback may contain several nested applications. Only a single
// scoped, non-visual calculated hit can be recovered after the outer call.
constexpr bool RecoverLocalPairedPvpHit(bool localOnline,bool verifiedPair,bool visualOnly,
                                       unsigned candidates,bool setterCalled,int32_t before,
                                       int32_t after,int32_t damage,uint32_t hpFlags,
                                       uint32_t targetFlags,uint32_t worldFlags){
    return localOnline&&verifiedPair&&!visualOnly&&candidates==1&&
           RecoverPlayerHit(true,setterCalled,before,after,damage,hpFlags,targetFlags,worldFlags);
}
// Experimental visual candidate, not a native TeamType.
constexpr int32_t EffectiveBody(Role role,int32_t source){return role==Role::Invader?2:source;}
constexpr bool SourceBodyValid(int32_t v){return v==0||v==8;}
// Rendering only: the actual actor/profile type remains unchanged.
constexpr bool LocalPhantomRequested(bool online,bool hosting,Role roster,Role admission,int stage){
    return online&&!hosting&&roster==Role::Invader&&admission==Role::Invader&&stage==2;
}
// Native graphics selector 063ecd0, body 2, ordinary invader variant.
constexpr uint8_t BlackPhantomPalette(bool alternate){return alternate?8u:3u;}
// Keep the renderer's high bit (a separate native command flag).
constexpr uint8_t GhostByte(uint8_t current,uint8_t value){
    return uint8_t((current&0x80u)|(value&0x7fu));
}
// HGEntityManager 0897144 returns a tagged unsigned handle, not an
// ordinary nonnegative integer. Bit 31 is the valid/allocated bit.
constexpr bool RenderHandleValid(uint32_t handle){
    return (handle&0x80000000u)!=0&&handle!=0xffffffffu;
}
template<class T> struct RenderValueOverride {
    T baseline=0,applied=0;
    bool owned=false;
    constexpr T Update(T current,T desired){
        if(!owned||current!=applied)baseline=current;
        applied=desired;owned=true;return desired;
    }
    constexpr T Release(T current){
        const auto restored=owned&&current==applied?baseline:current;
        *this={};return restored;
    }
};
using RenderOverride=RenderValueOverride<uint8_t>;
using RenderWordOverride=RenderValueOverride<uint32_t>;
inline constexpr uint32_t kFullPhantomStrength=0x3f800000u;
// Only known phantom types can be restored from a verified normal profile.
constexpr bool RecoverLocalBody(int32_t body,int32_t source){
    return (body==1||body==2)&&SourceBodyValid(source);
}
}
