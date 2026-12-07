#include "runtime/entity_sync/health_policy.h"
#include <cassert>
using namespace dsr::player_mimic::entity_sync;
int main(){
    Words a{kTrialMap,2,0,0,42,90,100,1,43,10,100};
    Words b{kTrialMap,2,0,0,42,40,100,1,43,0,100};
    assert(Valid(a)&&SameCatalog(a,b)&&UniqueSecondary(a,3));
    assert(NonfatalChange(90,40,100)&&NonfatalChange(40,90,100));
    assert(!NonfatalChange(10,0,100)&&!NonfatalChange(0,10,100));
    assert(!NonfatalChange(10,101,100)&&!NonfatalChange(10,10,100));
    b[4]=43;assert(!SameCatalog(a,b)&&!UniqueSecondary(b,3));
    b=a;b[0]=1;assert(!SameCatalog(a,b));
    b=a;b[7]=0;assert(!Valid(b));
    b={kTrialMap,2,1,0,42,90,100};assert(Valid(b)&&!SameCatalog(a,b));
}
