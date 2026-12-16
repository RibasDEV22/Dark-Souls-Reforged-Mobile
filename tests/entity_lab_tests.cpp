#include "runtime/entity_lab/catalog_policy.h"
#include <cassert>
using namespace dsr::entity_lab;
int main(){
    assert(ValidCount(1)&&ValidCount(2043)&&!ValidCount(2044)&&!ValidCount(0));
    assert(ModelName("c1234")&&!ModelName("c1/34")&&!ModelName("c12345"));
    assert(ValidTeam(-1)&&ValidTeam(13)&&!ValidTeam(5)&&!ValidTeam(19));
    assert(ValidDistance(300)&&!ValidDistance(0)&&!ValidDistance(1001));
    assert(GlobalPart(60,12,300,11)==71&&GlobalPart(60,12,300,12)==300);
    assert(SlotFromPart(60,12,300,2,301)==13&&SlotFromPart(60,12,300,2,72)==-1);
    assert(SlotFromPart(60,12,300,2,302)==-1);
    assert(NativeKey(7,12)!=NativeKey(7,13)&&CompactKey(7,12)!=CompactKey(7,13));
    Variant a,b;a.model=b.model="c1234";a.npc=100;b.npc=101;assert(a.Key()!=b.Key());
}
