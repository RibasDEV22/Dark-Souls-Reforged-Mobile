#include "runtime/mimic_visual_sync.h"
#include <cassert>
#include <array>
#include <optional>
#include <vector>
using namespace dsr::player_mimic::visual_sync;
struct Node {int32_t id; uintptr_t node;};
int main(){
    std::array<int32_t,123> wire;wire.fill(-1);
    wire[60]=-2;
    auto supported=[](int id){return id>=1&&id<=3;};
    assert(!Decode(wire,supported).available);
    wire[60]=1;wire[61]=1;wire[62]=2;wire[63]=99;
    auto snapshot=Decode(wire,supported);
    assert(snapshot.available&&snapshot.Contains(1)&&snapshot.Contains(2)&&!snapshot.Contains(99));
    assert(snapshot.ids[2]==-1);
    std::vector<Node> current,owned;
    std::vector<int32_t> rejected;
    int adds=0,removes=0;
    bool readable=true;
    auto read=[&]()->std::optional<std::vector<Node>>{if(!readable)return {};return current;};
    auto apply=[&](int32_t id){++adds;if(id!=3)current.push_back({id,uintptr_t(id+100)});};
    auto remove=[&](const Node& n){++removes;auto copy=n;current.erase(std::remove_if(current.begin(),current.end(),
        [&](const Node& x){return x.id==copy.id&&x.node==copy.node;}),current.end());};
    Reconcile(snapshot,owned,rejected,read,apply,remove);
    assert(adds==2&&owned.size()==2);
    Reconcile(snapshot,owned,rejected,read,apply,remove);
    assert(adds==2);
    wire.fill(-1);wire[60]=-2;readable=false;
    Reconcile(Decode(wire,supported),owned,rejected,read,apply,remove);
    assert(owned.size()==2&&removes==0);
    readable=true;
    // A different native node with the same ID is never removed.
    current[0].node=999;
    wire.fill(-1);wire[60]=3;
    Reconcile(Decode(wire,supported),owned,rejected,read,apply,remove);
    assert(removes==1&&current.size()==1&&current[0].node==999&&rejected.size()==1);
    Reconcile(Decode(wire,supported),owned,rejected,read,apply,remove);
    assert(adds==3);
    wire.fill(-1);
    Reconcile(Decode(wire,supported),owned,rejected,read,apply,remove);
    assert(rejected.empty());
    wire[60]=3;
    Reconcile(Decode(wire,supported),owned,rejected,read,apply,remove);
    assert(adds==4);
}
