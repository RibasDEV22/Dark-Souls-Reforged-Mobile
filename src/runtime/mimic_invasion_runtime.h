#pragma once
#include "runtime/mimic_invasion.h"
#include "runtime/mimic_runtime_access.h"
namespace dsr::player_mimic::invasion {
using namespace runtime_access;
// Never apply experimental phantom body types to slot zero. Only isolated
// remote replicas may use EffectiveBody. A fresh process starts with no cache.
struct LocalRecovery {
    uintptr_t manager=0,actor=0,profile=0;
    int32_t body=-1,source=-1;
    Clock::time_point since{},next{};
};
inline LocalRecovery recovery{};
inline std::atomic<const char*> visualStatus{"visual local normal"};
inline const char* LocalVisualStatus(){return visualStatus.load();}
inline int32_t SourceBody(const Heap& heap,uintptr_t,uintptr_t actor){
    return heap.Read<int32_t>(actor+0xac);
}
// Recover known legacy phantom values only when the authoritative personal
// profile is the same as slot zero's profile and independently says 0 or 8.
// Never modify a profile/save or guess a human/hollow state.
inline void TickLocalVisual(const Runtime& rt,const Heap& heap,uintptr_t personalProfile,bool safe){
    const auto live=ReadLivePlayerTable(rt,heap);
    if(!safe||!live||live.profile!=personalProfile){recovery={};return;}
    constexpr uint64_t kPlayerTable=0x1b02b20;
    // Read the personal profile through the character's already validated
    // profile pointer. An auxiliary multiplayer key must never be repaired.
    const int32_t body=heap.Read<int32_t>(live.local+0xac);
    const int32_t source=heap.Read<int32_t>(live.profile+0xa4);
    const int32_t key=heap.Read<int32_t>(live.local+0x500);
    const int32_t profileKey=heap.Read<int32_t>(live.profile+0x10);
    if(key!=profileKey||(key>=32760&&key<=32766)||!RecoverLocalBody(body,source)){
        recovery={};
        visualStatus=SourceBodyValid(body)?"visual local normal":"tipo local não confirmado; sem alteração";
        return;
    }
    const auto now=Clock::now();
    if(recovery.manager!=live.manager||recovery.actor!=live.local||recovery.profile!=live.profile||
       recovery.body!=body||recovery.source!=source){
        recovery={live.manager,live.local,live.profile,body,source,now,{}};return;
    }
    if(now-recovery.since<std::chrono::milliseconds(500)||now<recovery.next)return;
    recovery.next=now+std::chrono::seconds(1);
    uintptr_t refresh=0;
    std::memcpy(&refresh,reinterpret_cast<const void*>(rt.main.Addr(kPlayerTable+0x140)),sizeof(refresh));
    if(!TextTarget(rt,refresh))return;
    const auto confirmed=ReadLivePlayerTable(rt,heap);
    if(confirmed.manager!=live.manager||confirmed.local!=live.local||confirmed.profile!=live.profile||
       heap.Read<int32_t>(live.local+0xac)!=body||heap.Read<int32_t>(live.profile+0xa4)!=source)return;
    Write(live.local+0xac,source);
    arch::GuestCall<void>(reinterpret_cast<const void*>(refresh),live.local);
    if(heap.Read<int32_t>(live.local+0xac)==source){
        visualStatus="visual local restaurado da ficha pessoal";
        recovery={};
    }
}
}
