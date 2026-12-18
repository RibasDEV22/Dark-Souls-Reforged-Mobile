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
inline Observation Read(const Runtime& rt,const Heap& heap,uintptr_t local,uintptr_t remote){
    if(rt.main_nso.build_id_hex!=player_reader::kSwitch100BuildId)return {};
    const auto a=ReadNode(heap,local),b=ReadNode(heap,remote);
    if(!a.address||!b.address||a.address==b.address||a.parameter!=b.parameter||
       !NativePairStates(a.state,b.state)||
       !NativePairIdentity(a.actorHandle,b.actorHandle,a.partner,b.partner,a.param,b.param))return {};
    const auto live=ReadLivePlayerTable(rt,heap);
    if(!live||live.local!=local||!RegisteredMimic(rt,heap,live,remote))return {};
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
}
