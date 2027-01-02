#pragma once
#include "hle/nvn/enhanced_temporal/core.h"
#include <cstdint>
namespace dsr::hle::nvn::esr {
using temporal::Frame;
using temporal::Pair;
// The producer is a known pre-HUD guest frame, not a synthetic image.
// The presentation owner may be a different image from the input color.
// Metadata never owns a Vulkan handle or makes GPU completion claims.
class Capture {
public:
    void Reset() { core_.Reset(); pending_=false; owner_=0; previous_=-1; depth_=previous_depth_=false; }
    Pair Begin(const Frame& frame,uint64_t owner,bool depth) {
        if(pending_ || !owner) { Reset(); return {}; }
        pending_=true;owner_=owner;id_=frame.id;depth_=depth;
        auto pair=core_.Begin(frame);previous_depth_=pair.valid()&&pair.previous.current_depth_verified;
        return pair;
    }
    bool Pending()const{return pending_;}
    bool Matches(uint32_t id,uint64_t owner)const{return pending_&&id_==id&&owner_==owner&&owner;}
    int Previous()const{return previous_;}
    int Next()const{return previous_==0?1:0;}
    temporal::Core& Products(){return core_;}
    bool Depth()const{return pending_&&depth_;}
    bool PreviousDepth()const{return pending_&&previous_depth_;}
    bool Finish(uint32_t id,uint64_t owner,bool recorded) {
        if(!Matches(id,owner)||!recorded){Reset();return false;}
        core_.Finish(true);previous_=Next();pending_=false;owner_=0;depth_=false;return true;
    }
private:
    temporal::Core core_{};
    bool pending_=false,depth_=false,previous_depth_=false;
    uint64_t owner_=0;
    uint32_t id_=0;
    int previous_=-1;
};
inline bool EligibleExtent(uint32_t w,uint32_t h) {
    return w>=32&&h>=32&&w<=4096&&h<=4096&&uint64_t(w)*h<=2073600;
}
} // namespace dsr::hle::nvn::esr
