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
// Keep victim alignment owned through the paired clip instead of snapping
// almost immediately after its entry. Native playback takeover and pair-watch
// loss still cancel this bounded correction from the frame owner.
inline constexpr int64_t kDurationMs=1800;
struct Alignment {
    int32_t consumed=0;
    int64_t started=-1,lastSample=-1;
    Transform origin{},target{};
    bool active=false;
    // Scoped to a validated peer generation and receipt epoch by the caller.
    // A continuation or duplicate must not restart the same occurrence.
    bool Begin(int32_t occurrence,int64_t now,const Transform& from,const Transform& to){
        if(active||occurrence<=consumed||now<0||!from.Valid()||!to.Valid())return false;
        float distance2=0.f;
        for(size_t i=0;i<3;++i){const float d=to.position[i]-from.position[i];distance2+=d*d;}
        if(distance2>6.25f)return false;
        consumed=occurrence;started=now;lastSample=now;origin=from;target=to;
        active=true;return true;
    }
    // Returns the final sample exactly once. The caller must stop on
    // ownership loss, native playback takeover, or world/session changes.
    bool Sample(int64_t now,Transform& out){
        if(!active)return false;
        if(now<lastSample||now-started>kDurationMs+100){Cancel();return false;}
        // No redundant write at t=0 or repeated sampling of the same tick.
        if(now==lastSample)return false;
        lastSample=now;
        const float t=std::clamp(float(now-started)/float(kDurationMs),0.f,1.f);
        const float a=t*t*(3.f-2.f*t);
        for(size_t i=0;i<3;++i)out.position[i]=origin.position[i]+(target.position[i]-origin.position[i])*a;
        out.yaw=std::remainder(origin.yaw+std::remainder(target.yaw-origin.yaw,kTurn)*a,kTurn);
        if(t>=1.f)active=false;
        return true;
    }
    void Cancel(){active=false;started=lastSample=-1;}
};
}
