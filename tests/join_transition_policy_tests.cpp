#include "runtime/join_transition_policy.h"
#include <cassert>
using dsr::join_transition::Dispatch;
using dsr::join_transition::Observe;
int main(){
    assert(Observe(false,false,true,0)==Dispatch::Wait);
    assert(Observe(false,false,true,1499)==Dispatch::Wait);
    assert(Observe(false,false,true,1500)==Dispatch::Retry);
    assert(Observe(false,false,false,60000)==Dispatch::Wait);
    assert(Observe(true,false,false,0)==Dispatch::Started);
    assert(Observe(true,false,true,60000)==Dispatch::Started);
    assert(Observe(false,true,true,0)==Dispatch::Started);
    assert(Observe(false,true,false,0)==Dispatch::Started);
    using namespace dsr::join_transition;
    constexpr uint32_t burg=0x0a010000, firelink=0x0a020000, dlc=0x0c010000;
    assert(Decide(burg,burg,true,true)==Entry::SameMap);
    assert(Decide(burg,firelink,true,true)==Entry::CrossMap);
    assert(Decide(firelink,dlc,true,true)==Entry::CrossMap);
    assert(Decide(burg,0,true,true)==Entry::Wait);
    assert(Decide(0,burg,true,true)==Entry::Wait);
    assert(Decide(burg,burg,false,true)==Entry::Wait);
    assert(Decide(burg,firelink,true,false)==Entry::Wait);
    assert(Arrived(firelink,firelink,true,false,true));
    assert(Arrived(firelink,firelink,true,true,false));
    assert(!Arrived(burg,firelink,true,true,true));
    assert(!Arrived(firelink,firelink,false,true,true));
    assert(!Arrived(firelink,firelink,true,false,false));
    assert(CanSpawn(true,false,true,true,burg,burg));
    assert(!CanSpawn(true,false,true,true,burg,firelink));
    assert(!CanSpawn(true,true,true,true,burg,burg));
    assert(!CanSpawn(true,false,true,false,burg,burg));
    assert(!CanSpawn(false,false,true,true,burg,burg));
    assert(!CanSpawn(true,false,false,true,burg,burg));
}
