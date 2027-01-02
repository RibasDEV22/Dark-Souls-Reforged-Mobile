#pragma once
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace dsr::player_mimic::combat {
// Keep the existing 64-word optional P2P extension; schema-tagged records
// carry five attributes and the four weapons' actual durability.
inline constexpr std::size_t kSlots=4,kRecent=4,kRecordWords=8,kWords=(kSlots+kRecent)*kRecordWords;
inline constexpr int32_t kMaxAge=1500;
// Authority is per registered actor in the receiving game instance.
// Enemy health replication between instances is a separate protocol.
enum class HitAuthority { None, Offline, Host, Client, Blocked };
constexpr HitAuthority LocalAuthority(bool offlineBinding,bool sessionEnabled,bool hosting){
    return offlineBinding?HitAuthority::Offline:
        !sessionEnabled?HitAuthority::None:hosting?HitAuthority::Host:HitAuthority::Client;
}
constexpr bool ReservedMimicKey(int32_t key){return (key>=32760&&key<=32766);}
// The native faction matrix does not know the registered network replica's
// role. Check both PvP and replica-to-NPC; leave ordinary PvE untouched.
constexpr bool CheckFactionContact(bool playerContact,bool reservedAttacker,bool npcVictim){
    return playerContact||(reservedAttacker&&npcVictim);
}
// A synchronous native hit can change the animation before its nested
// Apply. Only the original directed contact and descriptor may inherit the
// already checked action. Verified native pair dispatch constructs its own
// descriptor, so that exact call frame may match by actor identity instead.
struct NativeContactKey {
    uintptr_t victim=0,attacker=0,payload=0;
    bool pairDispatch=false;
    constexpr bool Matches(uintptr_t v,uintptr_t a,uintptr_t p)const{
        return victim&&attacker&&v==victim&&a==attacker&&
            (pairDispatch||(payload&&p==payload));
    }
};
constexpr bool OnlineHit(HitAuthority a){return a==HitAuthority::Host||a==HitAuthority::Client;}
// Observe native presentation for authorized online hits and registered offline player actors.
constexpr bool ObserveNativePresentation(HitAuthority authority,bool playerContact){
    return playerContact&&(OnlineHit(authority)||authority==HitAuthority::Offline);
}
constexpr uintptr_t NativeHitMode(uintptr_t mode,HitAuthority authority){
    return (authority==HitAuthority::None||authority==HitAuthority::Blocked)?mode:mode&~uintptr_t(1);
}
// Process bit 0 suppresses native pair admission as well as damage.
 // Permit native admission only for an independently validated local contact;
 // Apply still uses visual-only mode for the incoming online replica.
constexpr bool IncomingPairCandidate(bool verified,bool applySiteReady,uint8_t pairMarker,
                                     uint8_t excluded,uintptr_t arg5){
    return verified&&applySiteReady&&pairMarker==1&&excluded==0&&(arg5&1u)==0;
}
constexpr uintptr_t IncomingProcessMode(uintptr_t mode,bool admitPair){
    return admitPair?mode&~uintptr_t(1):mode|uintptr_t(1);
}
constexpr uintptr_t IncomingApplyMode(uintptr_t mode){return mode|uintptr_t(1);}
// A replica must remain bound before either side of a remote PvP contact can
// treat it as a player target. Reserved Mimic keys also identify stale slots.
constexpr bool RequiresReplicaBinding(bool localActor,bool reservedMimic,bool hasBinding){
    return !localActor&&(reservedMimic||hasBinding);
}
// Keep nested Apply presentation-only if a PvP binding disappears mid-Process,
// in either local-to-replica or replica-to-local direction.
constexpr bool ScopePvpVisualFallback(bool incomingPvp,bool outgoingPvp){
    return incomingPvp||outgoingPvp;
}
constexpr bool RejectUnboundPlayerSource(bool attackerLocal,bool attackerHasBinding,
                                         bool victimBoundReplica,bool attackerNpc){
    return !attackerLocal&&!attackerHasBinding&&victimBoundReplica&&!attackerNpc;
}
constexpr int32_t VisualOnlyEquilibriumAmount(int32_t amount,bool visualOnly){
    return visualOnly?0:amount;
}
constexpr uintptr_t VisualOnlyEquilibriumPartner(uintptr_t partner,bool visualOnly){
    return visualOnly?uintptr_t(0):partner;
}
// Offline NPC -> Mimic forwarding reuses native Process in the same
// visual-only mode used for remote incoming hits. Bit 0 suppresses both HP
// damage and native pair admission; the local actor still chooses its own
// native reaction from the received impact context.
constexpr uintptr_t OfflineNpcReactionVisualMode(uintptr_t mode){
    return IncomingProcessMode(mode,false);
}
// FUN_71002D96B4 hardcodes the deferred HitReaction mode argument.
// Restore bit 0 only for a scoped visual-only local-player forward.
constexpr uintptr_t OfflineDeferredReactionMode(uintptr_t nativeMode,bool visualOnly){
    return visualOnly?(nativeMode|uintptr_t(1)):nativeMode;
}
// FUN_71002D9A68 has two gameplay-update branches. During a visual-only
// forward, remove both positive accumulation and the attacker-dependent path.
constexpr int32_t OfflineForwardEquilibriumAmount(int32_t amount,bool visualOnly){
    return VisualOnlyEquilibriumAmount(amount,visualOnly);
}
constexpr uintptr_t OfflineForwardEquilibriumPartner(uintptr_t partner,bool visualOnly){
    return VisualOnlyEquilibriumPartner(partner,visualOnly);
}
constexpr bool OfflineNpcReactionImpactAvailable(bool hasImpact,bool requireImpact){
    return hasImpact||!requireImpact;
}
constexpr bool OfflineDeferredReactionDispatchPolicy(bool deferredRequested,
    bool storedContextValid,bool nativeNodeValid,bool attackerResolved,
    bool competingPairOwned,bool alreadyPresented){
    return deferredRequested&&storedContextValid&&nativeNodeValid&&attackerResolved&&
        !competingPairOwned&&!alreadyPresented;
}
constexpr bool OfflineNpcReactionForwardPolicy(bool supportedBuild,bool offlineSession,
    bool npcAttacker,bool mimicVictim,bool registeredMimic,bool localPlayer,
    bool hasImpact,bool actionOwned,uintptr_t mode){
    return supportedBuild&&offlineSession&&npcAttacker&&mimicVictim&&registeredMimic&&
        localPlayer&&hasImpact&&!actionOwned&&(mode&uintptr_t(1))==0;
}
// A paired native call may contain ordinary Apply callbacks. Publish only
// the residual confirmed loss not already published by those callbacks.
constexpr int32_t ConfirmedPairResidual(int32_t before,int32_t after,int32_t accounted){
    if(before<=0||before>10000000||after<0||after>before||accounted<0||accounted>before-after)return 0;
    return before-after-accounted;
}
// An outer observer may request a fresh entry only if a nested callback
// has not already replaced the occurrence since the outer preflight.
constexpr bool PairResetRequested(bool requested,int32_t expected,int32_t actual){
    return requested&&(expected<0||expected==actual);
}
constexpr bool NativePairDamagePath(uint8_t marker,bool reciprocal,bool scoped){
    return marker==1||marker==2||reciprocal||scoped;
}
// Host receipts confirm observed native HP reductions. Never use a
// receipt as a command to subtract HP or identify an NPC in another world.
inline constexpr size_t kReceiptWords=7,kReceiptLimit=64;
using HitReceipt=std::array<int32_t,kReceiptWords>; // sequence, map, logical slot, generation, before, after, age
constexpr bool ValidHitReceipt(const HitReceipt& v){
    return v[0]>0&&v[1]>0&&v[2]>=0&&v[2]<5&&v[3]>0&&
           v[4]>0&&v[4]<=10000000&&v[5]>=0&&v[5]<v[4]&&
           v[6]>=0&&v[6]<=3000;
}
using Packet=std::array<int32_t,kWords>;
using Values=std::array<float,5>;
struct Key {
    int32_t a=0,b=0;
    bool operator==(const Key& other)const{return a==other.a&&b==other.b;}
    bool Valid()const{return a>0&&b>0;}
};
inline int32_t Bits(float x){int32_t b;std::memcpy(&b,&x,4);return b;}
inline float Float(int32_t b){float x;std::memcpy(&x,&b,4);return x;}
inline bool ValidValues(const Values& v){
    for(float x:v)if(!std::isfinite(x)||x<0.f||x>100000.f)return false;
    return true;
}
inline void ClearRecord(Packet& p,std::size_t i){for(std::size_t j=0;j<kRecordWords;++j)p[i*kRecordWords+j]=0;}
inline bool Put(Packet& p,std::size_t i,Key key,int32_t age,const Values& v){
    if(i>=kSlots+kRecent||!key.Valid()||age<0||age>kMaxAge||!ValidValues(v))return false;
    const auto at=i*kRecordWords;p[at]=key.a;p[at+1]=key.b;p[at+2]=age;
    for(std::size_t j=0;j<v.size();++j)p[at+3+j]=Bits(v[j]);
    return true;
}
inline bool Get(const Packet& p,std::size_t i,Key& key,int32_t& age,Values& v){
    if(i>=kSlots+kRecent)return false;
    const auto at=i*kRecordWords;key={p[at],p[at+1]};age=p[at+2];
    for(std::size_t j=0;j<v.size();++j)v[j]=Float(p[at+3+j]);
    return key.Valid()&&age>=0&&age<=kMaxAge&&ValidValues(v);
}
inline Packet Normalize(Packet p){
    for(std::size_t i=0;i<kSlots+kRecent;++i){Key key;int32_t age;Values v;
        if(!Get(p,i,key,age,v))ClearRecord(p,i);
    }return p;
}
// Schema tag separates native inputs from the two previous output protocols.
inline constexpr std::array<std::size_t,5> kStatOffsets{0x58,0x60,0x68,0x70,0x84};
using Stats=std::array<int32_t,5>;
inline constexpr Key kStatsKey{1,0x535441};
inline constexpr Key DurabilityKey(std::size_t slot,int32_t weapon){
    return weapon>=0&&weapon<0x7fffffff&&slot<kSlots?Key{weapon+1,int32_t(0x445552+slot)}:Key{};
}
inline bool ValidStats(const Stats& v){
    for(std::size_t i=0;i<v.size();++i)if(v[i]<(i==4?0:1)||v[i]>99)return false;
    return true;
}
inline bool PutStats(Packet& p,const Stats& v){
    if(!ValidStats(v))return false;
    Values f{};for(std::size_t i=0;i<v.size();++i)f[i]=float(v[i]);
    return Put(p,0,kStatsKey,0,f);
}
inline bool GetStats(const Packet& p,Stats& v){
    Key k;int32_t age;Values f{};
    if(!Get(p,0,k,age,f)||!(k==kStatsKey))return false;
    for(std::size_t i=0;i<v.size();++i){
        if(f[i]>99.f||std::floor(f[i])!=f[i])return false;
        v[i]=int32_t(f[i]);
    }
    return ValidStats(v);
}
inline bool PutDurability(Packet& p,std::size_t slot,int32_t weapon,int32_t value){
    if(slot>=kSlots||value<0||value>65535)return false;
    return Put(p,slot+1,DurabilityKey(slot,weapon),0,{float(value),0,0,0,0});
}
inline bool GetDurability(const Packet& p,std::size_t slot,int32_t weapon,int32_t& value){
    if(slot>=kSlots)return false;
    Key k;int32_t age;Values f{};
    if(!Get(p,slot+1,k,age,f)||!(k==DurabilityKey(slot,weapon))||f[0]>65535.f||std::floor(f[0])!=f[0])return false;
    value=int32_t(f[0]);return true;
}
}
