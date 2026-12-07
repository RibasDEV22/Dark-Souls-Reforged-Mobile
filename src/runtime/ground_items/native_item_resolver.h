#pragma once
#include "runtime/mimic_runtime_access.h"
#include <string>

namespace dsr::ground_items {
// Switch 1.0.0: game main+0x510f28 calls this exact getter with a packed item ID.
// It resolves the item's parameter and selects the player's armor variant.
// Only call on the guest pickup thread after the native insertion succeeds.
inline int32_t ResolveNativeItemIcon(const Runtime& rt,uint32_t code){
    using namespace player_mimic::runtime_access;
    if(rt.main_nso.build_id_hex!=player_reader::kSwitch100BuildId ||
       !arch::CanExecuteGuest() || rt.config.dry_run ||
       !TextTarget(rt,rt.main.Addr(0x511248)))return -1;
    const uint32_t cat=code>>28;
    if(cat!=0&&cat!=1&&cat!=2&&cat!=4)return -1;
    // The original armor branch dereferences GameDataMan + 0x10 + 0xfc.
    if(cat==1){
        Heap heap;uintptr_t manager=0;
        if(rt.main.size()<0x22cadc8+sizeof(manager))return -1;
        std::memcpy(&manager,reinterpret_cast<const void*>(rt.main.Addr(0x22cadc8)),sizeof(manager));
        if(!heap.Contains(manager,0x18))return -1;
        if(!heap.Contains(heap.Read<uintptr_t>(manager+0x10),0xfd,1))return -1;
    }
    const auto id=Call<uint64_t>(rt,0x511248,static_cast<uint64_t>(code));
    return id<=0xffffu?static_cast<int32_t>(id):-1;
}

// The native popup uses exact packed IDs for names. The parameter lookup rounds
// weapon/protector IDs to a multiple of 100, but the FMG lookup does not.
// Reproduce the read-only FMG dispatch at +0x5e7274, with the original
// override/base priority. This avoids invoking game code on an incomplete
// parameter manager and also covers confirmed pickups with no parameter row.
inline std::u16string ResolveNativeItemName(const Runtime& rt,uint32_t code){
    using namespace player_mimic::runtime_access;
    constexpr uint64_t msgSlot=0x2313468, offsetsSlot=0x22d63d8, ownersSlot=0x22e63d8;
    constexpr uint32_t slotCount=0x2000;
    if(rt.main_nso.build_id_hex!=player_reader::kSwitch100BuildId ||
       !arch::CanExecuteGuest() || rt.config.dry_run ||
       rt.main.size()<msgSlot+sizeof(uintptr_t) ||
       rt.main.size()<ownersSlot+slotCount*sizeof(uintptr_t))return {};
    const uint32_t cat=code>>28,id=code&0xfffffffu;
    if((cat!=0&&cat!=1&&cat!=2&&cat!=4)||id==0xfffffffu)return {};
    Heap heap;
    uintptr_t messages=0;
    std::memcpy(&messages,reinterpret_cast<const void*>(rt.main.Addr(msgSlot)),sizeof(messages));
    if(!heap.Contains(messages,0x3b8))return {};
    const uint64_t localized=cat==0?0x3a0:cat==1?0x3b0:cat==2?0x390:0x380;
    const uint64_t base=cat==0?0x60:cat==1?0x68:cat==2?0x70:0x58;
    for(uint64_t slot:{localized,base}){
        const auto table=heap.Read<uintptr_t>(messages+slot);
        if(!heap.Contains(table,0x1c,4))continue;
        const auto size=heap.Read<uint32_t>(table+4);
        const auto groups=heap.Read<uint32_t>(table+0xc);
        const auto strings=heap.Read<uint32_t>(table+0x10);
        const auto mapping=heap.Read<uint32_t>(table+0x14);
        if(size<0x1c||size>8*1024*1024||!heap.Contains(table,size,4)||
           !groups||groups>16000||strings>32000||mapping>=slotCount||
           0x1c+uint64_t(groups)*12>size)continue;
        uintptr_t offsets=0,owner=0;
        std::memcpy(&offsets,reinterpret_cast<const void*>(rt.main.Addr(offsetsSlot+mapping*sizeof(uintptr_t))),sizeof(offsets));
        std::memcpy(&owner,reinterpret_cast<const void*>(rt.main.Addr(ownersSlot+mapping*sizeof(uintptr_t))),sizeof(owner));
        // MappingPointer's owner table must identify this same FMG allocation.
        if(owner!=table||offsets<table+0x1c+uint64_t(groups)*12||
           offsets>table+size||uint64_t(strings)*4>table+size-offsets||
           !heap.Contains(offsets,uint64_t(strings)*4,4))continue;
        uint32_t lo=0,hi=groups;
        while(lo<hi){
            const uint32_t mid=lo+(hi-lo)/2;
            const auto row=table+0x1c+uint64_t(mid)*12;
            const auto first=heap.Read<uint32_t>(row+4),last=heap.Read<uint32_t>(row+8);
            if(first>last)break;
            if(id<first){hi=mid;continue;}
            if(id>last){lo=mid+1;continue;}
            const uint64_t index=uint64_t(heap.Read<uint32_t>(row))+id-first;
            if(index>=strings)break;
            const auto off=heap.Read<uint32_t>(offsets+index*4);
            if(!off||off%2||off>=size||table+off<offsets+uint64_t(strings)*4)break;
            std::u16string name;
            bool terminated=false;
            for(size_t i=0;i<=256&&uint64_t(off)+i*2+2<=size;++i){
                const auto ch=heap.Read<uint16_t>(table+off+i*2);
                if(!ch){terminated=true;break;}
                if(i==256||ch<0x20||ch==0x7f)break;
                name.push_back(static_cast<char16_t>(ch));
            }
            if(terminated&&!name.empty()&&name!=u"?WeaponName?"&&name!=u"?ProtectorName?"&&
               name!=u"?AccessoryName?"&&name!=u"?GoodsName?"&&name!=u"?ItemName?")return name;
            break;
        }
    }
    return {};
}

// The native TPF loader at main+0x58668c formats menutexture:/%s.tpf using
// 17 relocated UTF-16 names at main+0x1b28548, stride 0x28.
// Read immutable mapped data only. No calls into the guest or resource writes.
inline std::string ReadNativeMenuTextureNames(const Runtime& rt){
    using namespace player_mimic::runtime_access;
    if(rt.main_nso.build_id_hex!=player_reader::kSwitch100BuildId)return {};
    constexpr uint64_t table=0x1b28548, stride=0x28;
    if(rt.main.size()<table+16*stride+sizeof(uintptr_t))return {};
    const auto& ro=rt.main_nso.rodata;
    const uintptr_t start=rt.main.Addr(ro.mem_offset);
    std::string names;
    for(unsigned i=0;i<17;++i){
        uintptr_t ptr=0;
        std::memcpy(&ptr,reinterpret_cast<const void*>(rt.main.Addr(table+i*stride)),sizeof(ptr));
        if(ptr%2 || !InRange(start,ro.size,ptr,2))continue;
        std::string name;bool terminated=false;
        for(unsigned n=0;n<64;++n){
            if(!InRange(start,ro.size,ptr+2*n,2))break;
            uint16_t ch=0;std::memcpy(&ch,reinterpret_cast<const void*>(ptr+2*n),2);
            if(!ch){terminated=true;break;}
            if(!((ch>='0'&&ch<='9')||(ch>='a'&&ch<='z')||(ch>='A'&&ch<='Z')||ch=='_'||ch=='-'))break;
            name+=static_cast<char>(ch);
        }
        if(terminated&&!name.empty()){if(!names.empty())names+='\n';names+=name;}
    }
    return names;
}
}
