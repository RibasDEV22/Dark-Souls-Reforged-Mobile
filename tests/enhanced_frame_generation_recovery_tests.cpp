#include "hle/nvn/enhanced_frame_generation/recovery.h"
#include <cassert>
#include <cstdio>
using namespace dsr::hle::nvn::efg;
int main(){
    assert(ValidRecording(3,3));assert(!ValidRecording(3,4));
    Recovery r;assert(!r.Blocked(100));r.Trim(100);assert(r.Blocked(100));
    r.Trim(1000000000);assert(r.Blocked(2000000100));assert(!r.Blocked(3000000000));
    DropCooldown d;d.Observe(0);assert(d.AllowMulti());d.Observe(1);
    for(int i=0;i<89;++i){assert(!d.AllowMulti());d.Observe(1);}
    assert(!d.AllowMulti());d.Observe(1);assert(d.AllowMulti());
    d.Observe(2);assert(!d.AllowMulti());
    std::puts("Enhanced Frame Generation recovery: PASS");
}
