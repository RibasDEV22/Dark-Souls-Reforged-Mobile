#pragma once
#include <cstdint>

namespace dsr::player_mimic::combat::parry {
// Candidate observations are diagnostic only. A changed track, a blocked
// hit or zero damage is NOT confirmation that the native parry succeeded.
struct TrackMark {
    int32_t request=-1,clip=-1,token=-1;
    bool pending=false,oneShot=false;
    constexpr bool RequestValid()const{return request>=0&&request<=0xffffff;}
    constexpr bool TrackValid()const{return clip>=0&&clip<=0xffffff&&token>=0&&oneShot;}
};
constexpr bool NewCandidate(TrackMark before,TrackMark after){
    return (after.pending&&after.RequestValid()&&(!before.pending||before.request!=after.request))||
        (after.TrackValid()&&(!before.TrackValid()||before.clip!=after.clip||before.token!=after.token));
}
// Diagnostic follow-up only: the actual riposte opportunity is a separate
// native gameplay state. A contact never grants one of those opportunities.
inline constexpr int64_t kTraceDurationMs=350,kTraceIntervalMs=30;
struct TraceClock {
    int64_t contact=-1,next=-1,last=-1;
    constexpr bool Begin(int64_t now){
        if(now<0||now>INT64_MAX-kTraceDurationMs-kTraceIntervalMs)return false;
        contact=last=now;next=now+kTraceIntervalMs;return true;
    }
    constexpr bool Live(int64_t now)const{
        return contact>=0&&now>=last&&now-contact<=kTraceDurationMs;
    }
    constexpr bool Poll(int64_t now){
        if(!Live(now)||now<next)return false;
        last=now;next=now+kTraceIntervalMs;return true;
    }
};
// The verified native reciprocal pair can reverse the contact's roles.
// This is paired-action evidence, not a classification of parry success.
constexpr bool ReversedEntry(bool incoming,unsigned local,unsigned peer){
    return incoming&&local==1&&peer==2;
}
struct Identity {
    uint64_t epoch=0;
    int32_t slot=-1,generation=0,map=0;
    constexpr bool Valid()const{return epoch!=0&&slot>=0&&slot<5&&generation>0&&map>0;}
    constexpr bool operator==(const Identity&)const=default;
};
// Only an independently verified native success may call Open. The native
// observer must supply its actual remaining opportunity, not an arbitrary
// timing or a remotely supplied animation ID. This policy is deliberately
// separate from receipt damage authority.
struct Window {
    Identity owner{};
    int32_t occurrence=0;
    int64_t opened=-1,until=-1;
    bool active=false;
    constexpr bool Available(Identity id,int64_t now)const{
        return active&&owner==id&&now>=opened&&now<until;
    }
    constexpr bool Open(Identity id,int32_t serial,int64_t now,int32_t remainingMs){
        if(!id.Valid()||serial<=0||now<0||remainingMs<=0||remainingMs>10000||
           now>INT64_MAX-remainingMs||(owner==id&&serial<=occurrence))return false;
        owner=id;occurrence=serial;opened=now;until=now+remainingMs;active=true;return true;
    }
    constexpr bool Consume(Identity id,int64_t now){
        if(!Available(id,now))return false;
        Cancel();return true;
    }
    constexpr void Update(Identity id,int64_t now){
        if(active&&!Available(id,now))Cancel();
    }
    constexpr void Cancel(){active=false;opened=until=-1;}
    constexpr void Reset(){*this={};}
};
}
