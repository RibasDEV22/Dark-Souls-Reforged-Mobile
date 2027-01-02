#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstddef>
#include <optional>
#include <vector>

namespace dsr::player_mimic::visual_sync {
// The existing PSV state carries eight effect IDs. -2 means the source
// could not be read and must never be treated as an empty effect list.
struct Snapshot {
    std::array<int32_t,8> ids{};
    bool available=false;
    bool Contains(int32_t id) const {
        return available && std::find(ids.begin(),ids.end(),id)!=ids.end();
    }
};
template<class State, class Supported>
Snapshot Decode(const State& state,Supported supported) {
    Snapshot out;out.ids.fill(-1);
    if(state[60]==-2)return out;
    out.available=true;
    size_t n=0;
    for(size_t i=60;i<68;++i){
        const int32_t id=state[i];
        if(id<0||!supported(id)||out.Contains(id))continue;
        out.ids[n++]=id;
    }
    return out;
}
// The adapter owns all native calls. Only nodes previously created by that
// adapter may be removed. Missing reads leave ownership and state intact.
// This reconciles the existing native SpEffect path, which can have gameplay
// effects. It is not a particle-only spawn API.
template<class Owned,class Rejected,class Read,class Apply,class Remove>
void Reconcile(const Snapshot& wanted,Owned& owned,Rejected& rejected,
               Read read,Apply apply,Remove remove) {
    if(!wanted.available)return;
    if(!read())return;
    rejected.erase(std::remove_if(rejected.begin(),rejected.end(),
        [&](int32_t id){return !wanted.Contains(id);}),rejected.end());
    for(auto it=owned.begin();it!=owned.end();){
        auto current=read();if(!current)return;
        auto node=std::find_if(current->begin(),current->end(),[&](const auto& e){
            return e.id==it->id&&e.node==it->node;
        });
        if(node==current->end()){it=owned.erase(it);continue;}
        if(wanted.Contains(it->id)){++it;continue;}
        remove(*node);
        it=owned.erase(it);
    }
    for(const auto id:wanted.ids){
        if(id<0||std::find(rejected.begin(),rejected.end(),id)!=rejected.end())continue;
        auto current=read();if(!current)return;
        auto matches=[&](const auto& e){return e.id==id;};
        if(std::any_of(current->begin(),current->end(),matches))continue;
        apply(id);
        auto after=read();if(!after)return;
        auto added=std::find_if(after->begin(),after->end(),matches);
        if(added!=after->end())owned.push_back({added->id,added->node});
        else rejected.push_back(id);
    }
}
}
