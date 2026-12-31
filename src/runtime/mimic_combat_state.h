#pragma once
#include "runtime/mimic_combat.h"
#include "runtime/hybrid_animation/critical_capture.h"

namespace dsr::player_mimic::combat::state_sync {
// Two free records in the existing 64-word combat packet. Legacy peers
// simply ignore them. No addresses, raw native flags, HP or action commands.
inline constexpr size_t kBalanceSlot=5,kResourceSlot=6;
inline constexpr Key kBalanceKey{1,0x435342},kResourceKey{1,0x435352};
inline constexpr int32_t kStateMaxAge=400;
enum Flag : int32_t { ProtectionKnown=1, Protected=2, StabilityLocked=4, Paired=8 };
inline constexpr int32_t kFlagMask=ProtectionKnown|Protected|StabilityLocked|Paired;
struct Balance {
    int32_t current=0,maximum=0,flags=0,critical=-1;
    constexpr bool Has(Flag bit)const{return (flags&bit)!=0;}
    constexpr bool Depleted()const{return maximum>0&&current<=0;}
    // Observational only: the critical catalogue also contains paired
    // sequences. Do not treat this as proof of a native stagger transition.
    constexpr bool StaggerCandidate()const{return Depleted()&&critical>=0&&!Has(Paired);}
    constexpr bool Unprotected()const{return Has(ProtectionKnown)&&!Has(Protected);}
};
struct Resource {int32_t current=0,maximum=0;};
constexpr bool ValidBalance(const Balance& v){
    return v.maximum>=-50&&v.maximum<=99950&&v.current>=-50&&v.current<=v.maximum&&
        v.flags>=0&&(v.flags&~kFlagMask)==0&&(!v.Has(Protected)||v.Has(ProtectionKnown))&&
        (v.critical==-1||hybrid_animation::CriticalClip(v.critical));
}
constexpr bool ValidResource(const Resource& v){
    return v.maximum>=0&&v.maximum<=100000&&v.current>=0&&v.current<=v.maximum;
}
constexpr bool Fresh(int64_t sampleAge,int32_t recordAge){
    return sampleAge>=0&&sampleAge<=kStateMaxAge&&recordAge>=0&&recordAge<=kStateMaxAge&&
        sampleAge+recordAge<=kStateMaxAge;
}
inline bool Whole(float v){return std::isfinite(v)&&std::floor(v)==v;}
inline bool PutBalance(Packet& p,const Balance& v){
    ClearRecord(p,kBalanceSlot);
    if(!ValidBalance(v))return false;
    const uint32_t clip=uint32_t(v.critical+1);
    return Put(p,kBalanceSlot,kBalanceKey,0,{float(v.current+50),float(v.maximum+50),
        float(v.flags),float(clip&65535u),float(clip>>16)});
}
inline bool GetBalance(const Packet& p,int64_t sampleAge,Balance& v){
    Key key;int32_t age;Values f{};
    if(!Get(p,kBalanceSlot,key,age,f)||!(key==kBalanceKey)||!Fresh(sampleAge,age))return false;
    for(float x:f)if(!Whole(x))return false;
    if(f[2]>kFlagMask||f[3]>65535.f||f[4]>256.f)return false;
    const uint32_t clip=uint32_t(f[3])|(uint32_t(f[4])<<16);
    if(clip>0x1000000u)return false;
    const Balance parsed{int32_t(f[0])-50,int32_t(f[1])-50,int32_t(f[2]),int32_t(clip)-1};
    if(!ValidBalance(parsed))return false;
    v=parsed;return true;
}
inline bool PutResource(Packet& p,const Resource& v){
    ClearRecord(p,kResourceSlot);
    return ValidResource(v)&&Put(p,kResourceSlot,kResourceKey,0,{float(v.current),float(v.maximum),0,0,0});
}
inline bool GetResource(const Packet& p,int64_t sampleAge,Resource& v){
    Key key;int32_t age;Values f{};
    if(!Get(p,kResourceSlot,key,age,f)||!(key==kResourceKey)||!Fresh(sampleAge,age)||
       !Whole(f[0])||!Whole(f[1])||f[2]!=0||f[3]!=0||f[4]!=0)return false;
    const Resource parsed{int32_t(f[0]),int32_t(f[1])};
    if(!ValidResource(parsed))return false;
    v=parsed;return true;
}
} // namespace dsr::player_mimic::combat::state_sync
