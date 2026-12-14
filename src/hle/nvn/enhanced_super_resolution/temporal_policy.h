#pragma once
#include <algorithm>
#include <cstdint>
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
    bool CanRead(int slot,uint32_t frame,uint64_t epoch,const ResolveKey& key)const{
        return valid_&&slot==slot_&&uint32_t(frame-frame_)==1u&&epoch==epoch_&&key==key_;
    }
    void Commit(int slot,uint32_t frame,uint64_t epoch,const ResolveKey& key){
        valid_=slot>=0&&slot<=1;slot_=slot;frame_=frame;epoch_=epoch;key_=key;
    }
private:
    bool valid_=false;int slot_=-1;uint32_t frame_=0;uint64_t epoch_=0;ResolveKey key_{};
};
constexpr float TemporalStrength(int v){return float(std::clamp(v,0,100))*0.01f;}
}
