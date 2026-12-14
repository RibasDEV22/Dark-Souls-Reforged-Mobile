#pragma once
#include <algorithm>
#include <cstdint>
#include <cmath>
#include <chrono>
namespace dsr::hle::nvn::esr {
// Two source color/depth pairs and two output history images; conservative
// 8 bytes per color pixel and 4 per depth, plus reserve for flow and alignment.
constexpr uint64_t TemporalBytes(uint32_t sw,uint32_t sh,uint32_t dw,uint32_t dh){
    return uint64_t(sw)*sh*24+uint64_t(dw)*dh*16+4u*1024u*1024u;
}
constexpr bool TemporalExtent(uint32_t sw,uint32_t sh,uint32_t dw,uint32_t dh){
    return sw>=32&&sh>=32&&dw>=sw&&dh>=sh&&(dw>sw||dh>sh)&&
        dw<=4096&&dh<=4096&&uint64_t(dw)*dh<=2073600&&
        TemporalBytes(sw,sh,dw,dh)<=64u*1024u*1024u;
}
struct ResolveKey {
    uint32_t w=0,h=0,format=0,quality=0,effects=0,precision=0;
    bool depth=false;
    bool operator==(const ResolveKey&)const=default;
};
class ResolveHistory {
public:
    void Reset(){*this={};}
    bool HasPrevious(int slot,uint32_t frame,uint64_t epoch)const{
        return valid_&&slot==slot_&&uint32_t(frame-frame_)==1u&&epoch==epoch_;
    }
    bool CanRead(int slot,uint32_t frame,uint64_t epoch,const ResolveKey& key)const{
        return HasPrevious(slot,frame,epoch)&&key==key_;
    }
    void Commit(int slot,uint32_t frame,uint64_t epoch,const ResolveKey& key){
        valid_=slot>=0&&slot<=1;slot_=slot;frame_=frame;epoch_=epoch;key_=key;
    }
private:
    bool valid_=false;int slot_=-1;uint32_t frame_=0;uint64_t epoch_=0;ResolveKey key_{};
};
// Optional pressure controller: no periodic compilation or new queries.
// Sustained overload disables only temporal, not Spatial.
class TemporalBudget {
public:
    void Reset(){*this={};}
    bool Allowed()const{return !blocked_;}
    void Update(bool adaptive,double dt,double gpu,double target,bool valid){
        if(!adaptive){Reset();return;}
        if(!valid||!std::isfinite(dt)||dt<=0||dt>0.25||
           !std::isfinite(gpu)||!std::isfinite(target)||gpu<=0||target<=0){evidence_=0;return;}
        const bool condition=blocked_?gpu<target*0.72:gpu>target*0.98;
        if(!condition){evidence_=0;return;}
        evidence_+=dt;
        if(evidence_>=(blocked_?5.0:1.0)){blocked_=!blocked_;evidence_=0;}
    }
private:
    bool blocked_=false;double evidence_=0;
};
// A trim or sustained severe pressure must not immediately recreate GPU images.
// The render thread owns this policy; the clock is injectable for CPU tests.
class MemoryRecovery {
public:
    using Clock=std::chrono::steady_clock;
    using Time=Clock::time_point;
    bool Observe(Time now,bool trim,bool severe){
        if(trim||severe){
            until_=std::max(until_,now+std::chrono::seconds(5));
            blocked_=true;
        }
        if(blocked_&&now>=until_)blocked_=false;
        return !blocked_;
    }
    bool Allowed(Time now)const{return !blocked_||now>=until_;}
private:
    Time until_{};
    bool blocked_=false;
};
constexpr float TemporalStrength(int v){return float(std::clamp(v,0,100))*0.01f;}
}
