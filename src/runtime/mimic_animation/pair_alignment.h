#pragma once
#include <array>
#include <algorithm>
#include <cmath>
#include <cstdint>
namespace dsr::player_mimic::animation::pair_alignment {
struct Transform {
    std::array<float,3> position{};
    float yaw=0.f;
    bool Valid() const {
        for(float v:position) if(!std::isfinite(v)||std::abs(v)>20000.f)return false;
        return std::isfinite(yaw)&&std::abs(yaw)<=100.f;
    }
};
inline constexpr float kTurn=6.28318530718f;
inline constexpr int32_t kWindowFrames=60;
inline constexpr int32_t kStartFrame=2; // Ignore the unaligned first source frame.
inline constexpr int64_t kPublishIntervalMs=40;
inline constexpr int64_t kTargetStaleMs=350;
inline constexpr int64_t kFinalSettleMs=450;
inline constexpr int64_t kHardTimeoutMs=5000;
inline constexpr float kFollowTimeMs=85.f;
struct Alignment {
    int32_t consumed=0,sourceFrame=0;
    int64_t started=-1,lastSample=-1,lastTargetAt=-1,finalAt=-1;
    Transform origin{},current{},target{};
    bool active=false,finalFrame=false;
    bool Begin(int32_t occurrence,int32_t frame,int64_t now,const Transform& from,const Transform& to){
        if(active||occurrence<=consumed||frame<=0||frame>kWindowFrames||now<0||
           !from.Valid()||!to.Valid())return false;
        float distance2=0.f;
        for(size_t i=0;i<3;++i){const float d=to.position[i]-from.position[i];distance2+=d*d;}
        if(distance2>6.25f)return false;
        consumed=occurrence;sourceFrame=frame;started=lastSample=lastTargetAt=now;
        finalAt=frame==kWindowFrames?now:-1;
        origin=current=from;target=to;active=true;finalFrame=frame==kWindowFrames;
        return true;
    }
    bool UpdateTarget(int32_t occurrence,int32_t frame,int64_t now,const Transform& next){
        if(!active||occurrence!=consumed||frame<=sourceFrame||frame>kWindowFrames||
           now<lastTargetAt||!next.Valid())return false;
        float distance2=0.f;
        for(size_t i=0;i<3;++i){const float d=next.position[i]-origin.position[i];distance2+=d*d;}
        if(distance2>6.25f)return false;
        sourceFrame=frame;lastTargetAt=now;target=next;
        if(frame==kWindowFrames){finalFrame=true;finalAt=now;}
        return true;
    }
    bool Sample(int64_t now,Transform& out){
        if(!active)return false;
        if(now<lastSample||now-started>kHardTimeoutMs||
           (!finalFrame&&now-lastTargetAt>kTargetStaleMs)){Cancel();return false;}
        if(now==lastSample)return false;
        const float dt=float(now-lastSample);
        const float alpha=std::clamp(1.f-std::exp(-dt/kFollowTimeMs),0.f,1.f);
        for(size_t i=0;i<3;++i)current.position[i]+=(target.position[i]-current.position[i])*alpha;
        const float yawDelta=std::remainder(target.yaw-current.yaw,kTurn);
        current.yaw=std::remainder(current.yaw+yawDelta*alpha,kTurn);
        lastSample=now;
        if(finalFrame&&finalAt>=0&&now-finalAt>=kFinalSettleMs){current=target;active=false;}
        out=current;return true;
    }
    void Cancel(){active=false;finalFrame=false;sourceFrame=0;started=lastSample=lastTargetAt=finalAt=-1;}
};
}
