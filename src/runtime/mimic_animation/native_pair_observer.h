#pragma once
#include "runtime/mimic_animation/critical_actions.h"
#include "runtime/mimic_runtime_access.h"
namespace dsr::player_mimic::animation::native_pair {
using namespace runtime_access;
// Read-only Switch 1.0.0 layout, verified against the supplied Ghidra
// export. 316e18 writes reciprocal actor+8 handles and states 1/2;
// 317ec8 initializes owner, parameter, state and handle; 318210 uses them
// for native alignment. No guest calls or synthetic pointers.
struct Observation {
    uint32_t param=0xffffffffu;
    uint8_t localState=0,remoteState=0;
    explicit operator bool()const{return param!=0xffffffffu;}
    PairEvidence Evidence()const{
        if(!*this||param>0x7fffffffu)return {};
        return {int32_t(param),int32_t(localState)|(int32_t(remoteState)<<8)};
    }
};
struct Node {
    uintptr_t address=0,parameter=0;
    uint32_t actorHandle=0xffffffffu,partner=0xffffffffu,param=0xffffffffu;
    uint8_t state=0;
};
inline Node ReadNode(const Heap& heap,uintptr_t actor){
    if(!heap.Contains(actor,0x510))return {};
    const auto node=heap.Read<uintptr_t>(actor+0x3e8);
    if(!heap.Contains(node,0xb0)||heap.Read<uintptr_t>(node+8)!=actor)return {};
    const auto state=heap.Read<uint8_t>(node+0x20);
    if(state<1||state>6)return {};
    const auto parameter=heap.Read<uintptr_t>(node+0x10);
    if(!heap.Contains(parameter,0x3c,4))return {};
    return {node,parameter,heap.Read<uint32_t>(actor+8),heap.Read<uint32_t>(node+0x24),
            heap.Read<uint32_t>(node+0x18),state};
}
template<class Validate>
inline Observation ReadValidated(const Runtime& rt,const Heap& heap,uintptr_t local,uintptr_t remote,Validate validate){
    if(rt.main_nso.build_id_hex!=player_reader::kSwitch100BuildId)return {};
    const auto a=ReadNode(heap,local),b=ReadNode(heap,remote);
    if(!a.address||!b.address||a.address==b.address||a.parameter!=b.parameter||
       !NativePairStates(a.state,b.state)||
       !NativePairIdentity(a.actorHandle,b.actorHandle,a.partner,b.partner,a.param,b.param))return {};
    if(!validate())return {};
    // Re-read the state and reciprocal handles after ownership validation.
    if(heap.Read<uint8_t>(a.address+0x20)!=a.state||
       heap.Read<uint8_t>(b.address+0x20)!=b.state||
       heap.Read<uint32_t>(a.address+0x24)!=a.partner||
       heap.Read<uint32_t>(b.address+0x24)!=b.partner||
       heap.Read<uintptr_t>(a.address+8)!=local||
       heap.Read<uintptr_t>(b.address+8)!=remote||
       heap.Read<uintptr_t>(a.address+0x10)!=a.parameter||
       heap.Read<uintptr_t>(b.address+0x10)!=b.parameter||
       heap.Read<uint32_t>(a.address+0x18)!=a.param||
       heap.Read<uint32_t>(b.address+0x18)!=b.param||
       heap.Read<uint32_t>(local+8)!=a.actorHandle||
       heap.Read<uint32_t>(remote+8)!=b.actorHandle||
       heap.Read<uintptr_t>(local+0x3e8)!=a.address||
       heap.Read<uintptr_t>(remote+0x3e8)!=b.address)return {};
    return {a.param,a.state,b.state};
}
inline Observation Read(const Runtime& rt,const Heap& heap,uintptr_t local,uintptr_t remote){
    return ReadValidated(rt,heap,local,remote,[&]{
        const auto live=ReadLivePlayerTable(rt,heap);
        return live&&live.local==local&&RegisteredMimic(rt,heap,live,remote);
    });
}
// The native partner handle indexes the same group table used by the entity
// health registry, but its index encoding is NOT the health registry key.
// Validated on Switch 1.0.0; no guest call and no global entity scan.
struct EntityPair {
    uintptr_t actor=0;
    Observation pair{};
    explicit operator bool()const{return actor&&bool(pair);}
};
inline uintptr_t ResolveEntityHandle(const Runtime& rt,const Heap& heap,const LivePlayerTable& live,uint32_t handle){
    if(!live||handle==0xffffffffu||!heap.Contains(live.manager,0x548)||
       heap.Read<int32_t>(live.manager+0x544)!=0)return 0;
    const auto slot=DecodeEntityPairHandle(handle);
    if(!slot.Valid())return 0;
    const uint32_t group=slot.group,index=slot.index;
    const auto data=heap.Read<uintptr_t>(live.manager+8);
    if(!heap.Contains(data,0x1c))return 0;
    const int groups=heap.Read<int32_t>(data+0x18);
    if(groups<0||groups>62||group>=uint32_t(groups+2))return 0;
    const auto address=live.manager+0x430+size_t(group)*8;
    const auto g=heap.Read<uintptr_t>(address);
    if(!heap.Contains(g,0x10))return 0;
    const auto count=heap.Read<int32_t>(g);
    const auto entries=heap.Read<uintptr_t>(g+8);
    if(count<=0||count>2048||index>=uint32_t(count)||!heap.Contains(entries,size_t(count)*0x38))return 0;
    const auto entry=entries+size_t(index)*0x38;
    const auto actor=heap.Read<uintptr_t>(entry);
    if(!actor||actor==live.local||!heap.Contains(actor,0x510)||
       heap.Read<uintptr_t>(actor)!=rt.main.Addr(0x1b02148)||
       heap.Read<uint32_t>(actor+8)!=handle||
       heap.Read<uint32_t>(actor+0xb4)!=((group<<11)|index)||
       heap.Read<int32_t>(actor+0x500)<0)return 0;
    if(heap.Read<uintptr_t>(live.manager+8)!=data||
       heap.Read<int32_t>(data+0x18)!=groups||
       heap.Read<uintptr_t>(address)!=g||heap.Read<int32_t>(g)!=count||
       heap.Read<uintptr_t>(g+8)!=entries||heap.Read<uintptr_t>(entry)!=actor)return 0;
    return actor;
}
struct EntityClaim {
    uintptr_t actor=0;
    Node source{};
    explicit operator bool()const{return actor&&source.address;}
};
// A claim is not reciprocal proof. It identifies the intended local entity
// from the source's real native node, without inventing the target state.
inline EntityClaim ReadEntityClaim(const Runtime& rt,const Heap& heap,uintptr_t player){
    if(rt.main_nso.build_id_hex!=player_reader::kSwitch100BuildId)return {};
    const auto node=ReadNode(heap,player);
    if(!node.address||node.param>0x7fffffffu)return {};
    const auto live=ReadLivePlayerTable(rt,heap);
    if(!live||(player!=live.local&&!RegisteredMimic(rt,heap,live,player)))return {};
    const auto actor=ResolveEntityHandle(rt,heap,live,node.partner);
    if(!actor||actor==player)return {};
    const auto current=ReadNode(heap,player);
    if(current.address!=node.address||current.parameter!=node.parameter||current.param!=node.param||
       current.state!=node.state||current.partner!=node.partner||current.actorHandle!=node.actorHandle)return {};
    const auto currentLive=ReadLivePlayerTable(rt,heap);
    if(!currentLive||currentLive.manager!=live.manager||currentLive.entries!=live.entries||
       currentLive.local!=live.local||currentLive.profile!=live.profile||
       (player!=currentLive.local&&!RegisteredMimic(rt,heap,currentLive,player))||
       ResolveEntityHandle(rt,heap,currentLive,node.partner)!=actor)return {};
    return {actor,node};
}
inline EntityPair ReadEntity(const Runtime& rt,const Heap& heap,uintptr_t player){
    const auto claim=ReadEntityClaim(rt,heap,player);
    if(!claim)return {};
    const auto actor=claim.actor;
    const auto pair=ReadValidated(rt,heap,player,actor,[&]{
        const auto current=ReadEntityClaim(rt,heap,player);
        return current.actor==actor&&current.source.address==claim.source.address&&
            current.source.param==claim.source.param&&current.source.partner==claim.source.partner;
    });
    return pair?EntityPair{actor,pair}:EntityPair{};
}
}
