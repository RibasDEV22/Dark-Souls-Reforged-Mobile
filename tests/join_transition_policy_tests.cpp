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
}
