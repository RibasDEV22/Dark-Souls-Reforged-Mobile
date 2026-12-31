#include "runtime/mimic_animation/offline_defense.h"
#include <cassert>
using namespace dsr::player_mimic::animation;
int main(){
    DefenseCatalog catalog;
    catalog.guard.Add({0,123});
    catalog.guard.Add({0,123});
    catalog.guard.Add({12,456});
    catalog.guard.Add({14,-1});
    catalog.parry.Add({14,456});
    assert(catalog.guard.count==1&&catalog.parry.count==1);
    assert(catalog.Contains({0,123})&&catalog.Contains({14,456}));
    assert(!catalog.Contains({14,123})&&!catalog.Contains({0,456}));
    for(int i=0;i<30;++i)catalog.guard.Add({0,1000+i});
    assert(catalog.guard.count==catalog.guard.keys.size());
    assert(!catalog.Contains({0,1029}));
}
