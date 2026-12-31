#pragma once
#include "hle/nvn/enhanced_temporal/capture.h"
#include "hle/nvn/enhanced_temporal/flow_policy.h"
#include "hle/nvn/enhanced_temporal/profile.h"
#include <cstdint>
namespace dsr::hle::nvn::temporal {
// A renderer-thread transaction. The owner retains all GPU images and
// records barriers on its queue. These flags indicate recorded producers,
// not fence completion or permission to read data on a different queue.
enum class Product:uint8_t { Luma=1, Forward=2, Reverse=4, Scene=8 };
class Core {
public:
    void Reset() {
        history_.Reset(); pair_={}; active_=false;
        products_=0; cached_=-1; pending_=-1;
        ++epoch_;
    }
    Pair Begin(const Frame& frame) {
        // A forgotten transaction must never expose its unfinished products.
        if(active_) Reset();
        pair_=history_.Inspect(frame);
        active_=true;products_=0;pending_=-1;
        if(!pair_.valid()) cached_=-1;
        return pair_;
    }
    bool Has(Product p)const {
        return active_&&pair_.valid()&&(products_&uint8_t(p))!=0;
    }
    int PreviousLuma()const {
        return active_&&pair_.valid()&&cached_>=0&&cached_frame_==pair_.previous.id
            ?cached_:-1;
    }
    int NextLuma()const {return PreviousLuma()==0?1:0;}
    int CurrentLuma()const {return Has(Product::Luma)?pending_:-1;}
    bool PublishLuma(int slot) {
        if(!active_||!pair_.valid()||slot<0||slot>1||
            slot==PreviousLuma()||Has(Product::Luma))return false;
        pending_=slot;products_|=uint8_t(Product::Luma);return true;
    }
    bool PublishFlow(bool reverse) {
        if(!Has(Product::Luma)||Has(Product::Forward))return false;
        products_|=uint8_t(Product::Forward);
        if(reverse)products_|=uint8_t(Product::Reverse);
        return true;
    }
    void InvalidateFlow() {
        products_&=uint8_t(Product::Luma);
    }
    bool PublishScene() {
        if(!Has(Product::Forward))return false;
        products_|=uint8_t(Product::Scene);return true;
    }
    // Commit only after the real-color history copy was successfully queued.
    // Synthetic output must never be committed as the real reference.
    void Finish(bool color_recorded) {
        if(!active_||!color_recorded||!ValidFrame(pair_.current)){Reset();return;}
        history_.Commit(pair_.current);
        cached_=Has(Product::Luma)?pending_:-1;
        cached_frame_=pair_.current.id;
        active_=false;products_=0;pending_=-1;pair_={};
    }
    uint64_t Epoch()const{return epoch_;}
private:
    History history_{};
    Pair pair_{};
    bool active_=false;
    uint8_t products_=0;
    int cached_=-1,pending_=-1;
    uint32_t cached_frame_=0;
    uint64_t epoch_=1;
};
} // namespace dsr::hle::nvn::temporal
