#pragma once
#include "runtime/mimic_invasion.h"
#include "runtime/mimic_runtime_access.h"
#include <array>
#include "common/log.h"
namespace dsr::player_mimic::invasion {
using namespace runtime_access;
// Slot zero never receives a phantom body type. Its invasion appearance
// is an independent render-only override; a fresh process starts empty.
struct LocalRecovery {
    uintptr_t manager=0,actor=0,profile=0;
    int32_t body=-1,source=-1;
    Clock::time_point since{},next{};
};
inline LocalRecovery recovery{};
inline std::atomic<const char*> visualStatus{"visual local normal"};
inline std::atomic<const char*> phantomRenderStatus{nullptr};
inline const char* LocalVisualStatus(){
    const auto s=phantomRenderStatus.load();return s?s:visualStatus.load();
}
// Verified 1.0.0 model constructors: 0593c4c (actor+0x40) and
// 058eaf8 (actor+0x7e8). Native visual setters 059422c/05942dc and
// 0590e10/0590e64 mark the same render dirty flags. No body, profile,
// faction, equipment, save or animation state is changed.
struct RenderLayout {
    size_t actorOffset,objectSize,ghostOffset,paletteOffset,dirtyOffset;
    uint64_t vtable;
};
inline constexpr std::array<RenderLayout,2> renderLayouts{{
    {0x40,0xd0,0x80,0x81,0x74,0x1b29928},
    {0x7e8,0x190,0xa8,0xa9,0x9c,0x1b29860}
}};
struct RenderModel {
    uintptr_t object=0;
    uint32_t id=0;
    RenderOverride ghost{},palette{};
    RenderWordOverride strength{};
    Clock::time_point nextRefresh{};
};
struct PhantomRenderLease {
    uintptr_t manager=0,actor=0,profile=0;
    int32_t key=-1;
    std::array<RenderModel,2> models{};
};
inline PhantomRenderLease phantomLease{};
inline std::array<std::atomic<uint32_t>,2> phantomHandles{};
inline std::atomic<uint32_t> phantomPalette{3};
// Independent offline visual ownership: publish handle and palette together.
inline std::array<std::atomic<uint64_t>,2> offlinePaletteModels{};
inline void ClearOfflinePalette(){for(auto& slot:offlinePaletteModels)slot.store(0);}
inline void PublishOfflinePalette(size_t model,uint32_t handle,uint8_t palette){
    offlinePaletteModels[model].store((uint64_t(handle)<<8)|palette);
}
inline int OfflinePalette(size_t model,uint32_t handle){
    const auto value=offlinePaletteModels[model].load();
    return RenderHandleValid(handle)&&(value>>8)==handle?int(value&0xff):-1;
}
inline std::atomic<unsigned> phantomCommandHooks{0},phantomCommands{0};
inline void ClearPhantomHandles(){for(auto& h:phantomHandles)h=0;}
inline bool OwnsPhantomHandle(size_t model,uint32_t handle){
    return RenderHandleValid(handle)&&phantomHandles[model].load()==handle;
}
// Native graphics command consumers 05a6d34 (body) and 059c118
// (equipment). Override only the exact tagged local model handle, never
// the global material selector or actor/profile/body type.
inline void BodyGhostCommand(uintptr_t writer,uint32_t handle,uint32_t ghost){
    if(OwnsPhantomHandle(0,handle)||OfflinePalette(0,handle)>=0){ghost=1;++phantomCommands;}
    Call(GetRuntime(),0x5ae7a4,writer,handle,ghost);
}
inline void BodyPaletteCommand(float strength,uintptr_t writer,uint32_t handle,uint32_t palette){
    const int offline=OfflinePalette(0,handle);
    if(OwnsPhantomHandle(0,handle)){strength=1.f;palette=phantomPalette.load();++phantomCommands;}
    else if(offline>=0){strength=1.f;palette=uint32_t(offline);++phantomCommands;}
    Call(GetRuntime(),0x5ae844,strength,writer,handle,palette);
}
inline void EquipmentGhostCommand(uintptr_t writer,uint32_t handle,uint32_t ghost){
    if(OwnsPhantomHandle(1,handle)||OfflinePalette(1,handle)>=0){ghost=1;++phantomCommands;}
    Call(GetRuntime(),0x5a3b68,writer,handle,ghost);
}
inline void EquipmentPaletteCommand(uintptr_t writer,uint32_t handle,uint32_t palette){
    const int offline=OfflinePalette(1,handle);
    if(OwnsPhantomHandle(1,handle)){palette=phantomPalette.load();++phantomCommands;}
    else if(offline>=0){palette=uint32_t(offline);++phantomCommands;}
    Call(GetRuntime(),0x5a3c08,writer,handle,palette);
}
inline void InstallPhantomCommands(Runtime& rt){
    if(rt.main_nso.build_id_hex!=player_reader::kSwitch100BuildId)return;
    struct Site {uint64_t begin,end,target;const void* hook;};
    const std::array<Site,4> sites{{
        {0x5a6d34,0x5a6f9c,0x5ae7a4,reinterpret_cast<const void*>(&BodyGhostCommand)},
        {0x5a6d34,0x5a6f9c,0x5ae844,reinterpret_cast<const void*>(&BodyPaletteCommand)},
        {0x59c118,0x59c484,0x5a3b68,reinterpret_cast<const void*>(&EquipmentGhostCommand)},
        {0x59c118,0x59c484,0x5a3c08,reinterpret_cast<const void*>(&EquipmentPaletteCommand)}
    }};
    for(const auto& site:sites){
        uint64_t found=0;unsigned count=0;
        for(uint64_t pc=site.begin;pc<site.end;pc+=4){
            if(!TextTarget(rt,rt.main.Addr(pc)))break;
            uint32_t op=0;std::memcpy(&op,reinterpret_cast<const void*>(rt.main.Addr(pc)),4);
            const auto expected=0x94000000u|(uint32_t((int64_t(site.target)-int64_t(pc))/4)&0x03ffffffu);
            if(op==expected){found=pc;++count;}
        }
        if(count!=1)continue;
        const auto expected=0x94000000u|(uint32_t((int64_t(site.target)-int64_t(found))/4)&0x03ffffffu);
        std::string error;
        if(rt.main.HookCall(found,expected,site.hook,&error))++phantomCommandHooks;
    }
    LOGI("PlayerMimic","native phantom graphics hooks=%u/4",phantomCommandHooks.load());
}
inline uintptr_t ReadRenderModel(const Runtime& rt,const Heap& heap,const LivePlayerTable& live,const RenderLayout& layout){
    if(!heap.Contains(live.local,0x7f0))return 0;
    const auto object=heap.Read<uintptr_t>(live.local+layout.actorOffset);
    if(!heap.Contains(object,layout.objectSize)||heap.Read<uintptr_t>(object)!=rt.main.Addr(layout.vtable)||
       !RenderHandleValid(heap.Read<uint32_t>(object+8)))return 0;
    // Reject any shared model pointer, including cross-layout aliases.
    for(size_t i=1;i<6;++i){
        const auto peer=heap.Read<uintptr_t>(live.entries+i*0x38);
        if(!peer)continue;
        if(!heap.Contains(peer,0x7f0))return 0;
        for(const auto& other:renderLayouts)
            if(heap.Read<uintptr_t>(peer+other.actorOffset)==object)return 0;
    }
    return object;
}
// Body palette command 05ae844 carries a float intensity as well as
// its palette. Equipment command 05a3c08 carries only the palette.
inline bool HasRenderStrength(const RenderLayout& layout){return layout.actorOffset==0x40;}
inline void RenderValues(const Heap& heap,uintptr_t model,const RenderLayout& layout,
                         uint8_t ghost,uint8_t palette,uint32_t strength=kFullPhantomStrength){
    const auto oldGhost=heap.Read<uint8_t>(model+layout.ghostOffset);
    const auto oldPalette=heap.Read<uint8_t>(model+layout.paletteOffset);
    uint32_t dirty=0;
    const auto g=GhostByte(oldGhost,ghost);
    if(g!=oldGhost){Write(model+layout.ghostOffset,g);dirty|=8u;}
    if(palette!=oldPalette){Write(model+layout.paletteOffset,palette);dirty|=0x10u;}
    if(HasRenderStrength(layout)&&heap.Read<uint32_t>(model+0x88)!=strength){
        Write(model+0x88,strength);dirty|=0x10u;
    }
    if(dirty)Write(model+layout.dirtyOffset,heap.Read<uint32_t>(model+layout.dirtyOffset)|dirty);
}
inline void TickInvaderRender(const Runtime& rt,const Heap& heap,bool safe,bool requested){
    ClearPhantomHandles();
    if(!requested&&!phantomLease.actor){phantomRenderStatus=nullptr;return;}
    const auto live=ReadLivePlayerTable(rt,heap);
    if(!live){
        // A transient missing table is not proof of destruction. Preserve
        // metadata only; never dereference cached pointers. Restore if the
        // same live identity returns, discard on confirmed replacement.
        phantomRenderStatus=(requested||phantomLease.actor)?"black phantom · aguardando identidade segura":nullptr;
        return;
    }
    const auto key=heap.Read<int32_t>(live.local+0x500);
    const bool same=phantomLease.manager==live.manager&&phantomLease.actor==live.local&&
        phantomLease.profile==live.profile&&phantomLease.key==key;
    if(!same)phantomLease={};
    if(!safe){
        phantomRenderStatus=requested?"black phantom · aguardando modelo seguro":nullptr;
        return; // do not touch a model during native destruction/loading
    }
    if(key>=32760&&key<=32766){
        phantomLease={};phantomRenderStatus=requested?"black phantom · identidade da ficha recusada":nullptr;return;
    }
    // Appearance is owned by the validated slot-zero render handles,
    // not by the persistent profile or network snapshot role.
    const bool active=requested&&(same||heap.Read<int32_t>(live.local+0x388)>0);
    if(active&&!same)phantomLease={live.manager,live.local,live.profile,key,{}};
    if(!active&&!same){
        phantomRenderStatus=requested?"black phantom · corpo ou HP não elegível":nullptr;return;
    }
    const bool alternate=(heap.Read<uint8_t>(live.local+0x279)&0x20u)!=0;
    phantomPalette=BlackPhantomPalette(alternate);
    unsigned applied=0;
    for(size_t i=0;i<renderLayouts.size();++i){
        const auto& layout=renderLayouts[i];
        auto& model=phantomLease.models[i];
        const auto object=ReadRenderModel(rt,heap,live,layout);
        if(!object){
            // Retain only identity metadata for an unavailable model; never
            // write through the old pointer. Retry if it becomes live again.
            continue;
        }
        const auto id=heap.Read<uint32_t>(object+8);
        if(model.object!=object||model.id!=id)model={object,id,{},{},{}};
        const auto ghost=uint8_t(heap.Read<uint8_t>(object+layout.ghostOffset)&0x7f);
        const auto palette=heap.Read<uint8_t>(object+layout.paletteOffset);
        const bool hasStrength=HasRenderStrength(layout);
        const auto currentStrength=hasStrength?heap.Read<uint32_t>(object+0x88):0u;
        if(active){
            const auto g=model.ghost.Update(ghost,1);
            const auto p=model.palette.Update(palette,BlackPhantomPalette(alternate));
            const auto strength=hasStrength?model.strength.Update(currentStrength,kFullPhantomStrength):0u;
            RenderValues(heap,object,layout,g,p,strength);
            phantomHandles[i]=id;
            // Reissue the native commands after model/material resets even
            // when the cached palette bytes already equal the target.
            const auto now=Clock::now();
            if(now>=model.nextRefresh){
                Write(object+layout.dirtyOffset,heap.Read<uint32_t>(object+layout.dirtyOffset)|0x18u);
                model.nextRefresh=now+std::chrono::milliseconds(250);
            }
            ++applied;
        }else{
            const auto g=model.ghost.Release(ghost);
            const auto p=model.palette.Release(palette);
            const auto strength=hasStrength?model.strength.Release(currentStrength):0u;
            RenderValues(heap,object,layout,g,p,strength);
        }
    }
    if(!active){
        // An unavailable model may still be alive during a transient change.
        // Keep only its ownership record until it is validated or replaced.
        bool pending=false;
        for(const auto& model:phantomLease.models)pending|=model.ghost.owned||model.palette.owned||model.strength.owned;
        if(!pending)phantomLease={};
        phantomRenderStatus=pending?"black phantom · aguardando restauração":nullptr;
    }else{
        phantomRenderStatus=applied==2?"black phantom · modelos locais (2/2)":
            applied==1?"black phantom · visual parcial (1/2)":"black phantom · modelos aguardando validação";
    }
}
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
