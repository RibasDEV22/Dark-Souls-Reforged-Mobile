#pragma once
#include <cstdint>
#include <algorithm>
namespace dsr::hle::nvn::efg {
// The ordered recorder publishes fault generations; older synthetic jobs
// are never presented after a temporal producer failed.
inline bool ValidRecording(uint64_t queued,uint64_t current) {return queued==current;}
class Recovery {
public:
    void Trim(int64_t now){until_=std::max(until_,now+int64_t(2'000'000'000));}
    bool Blocked(int64_t now)const{return now<until_;}
private:int64_t until_=0;
};
class DropCooldown {
public:
    void Observe(uint64_t total) {
        if(total!=seen_){seen_=total;remaining_=90;}
        else if(remaining_>0)--remaining_;
    }
    bool AllowMulti()const{return remaining_==0;}
private:uint64_t seen_=0;int remaining_=0;
};
} // namespace dsr::hle::nvn::efg
