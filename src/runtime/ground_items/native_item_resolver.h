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

// Switch 1.0.0: FrpgMenuDlgItemGet at main+0x510f28 invokes main+0x511118
// for text_name, with the same packed ID used for the icon. The getter validates
// the category-specific parameter and then dispatches to the localized FMG lookup.
// Copy the result immediately on the guest thread; never retain guest pointers.
inline std::u16string ResolveNativeItemName(const Runtime& rt,uint32_t code){
    using namespace player_mimic::runtime_access;
    constexpr uint64_t getter=0x511118,msgSlot=0x2313468,paramSlot=0x2313a00;
    if(rt.main_nso.build_id_hex!=player_reader::kSwitch100BuildId ||
       !arch::CanExecuteGuest() || rt.config.dry_run ||
       !TextTarget(rt,rt.main.Addr(getter)))return {};
    const uint32_t cat=code>>28;
    if((cat!=0&&cat!=1&&cat!=2&&cat!=4)||(code&0xfffffffu)==0xfffffffu)return {};
    if(rt.main.size()<paramSlot+sizeof(uintptr_t))return {};
    Heap heap;
    uintptr_t messages=0,params=0;
    std::memcpy(&messages,reinterpret_cast<const void*>(rt.main.Addr(msgSlot)),sizeof(messages));
    std::memcpy(&params,reinterpret_cast<const void*>(rt.main.Addr(paramSlot)),sizeof(params));
    if(!heap.Contains(messages,0x3b8))return {};
    const uint32_t index=cat==4?3:cat;
    if(!heap.Contains(params,0x48*index+0x20) ||
       heap.Read<int32_t>(params+0x48*index+0x10)<=0)return {};
    const auto param=heap.Read<uintptr_t>(params+0x48*index+0x18);
    if(!heap.Contains(param,0x40))return {};
    // The game tries the localized override table first, then the base table.
    const uint64_t localized=cat==0?0x3a0:cat==1?0x3b0:cat==2?0x390:0x380;
    const uint64_t base=cat==0?0x60:cat==1?0x68:cat==2?0x70:0x58;
    const auto a=heap.Read<uintptr_t>(messages+localized);
    const auto b=heap.Read<uintptr_t>(messages+base);
    if(!a&&!b)return {};
    if((a&&!heap.Contains(a,0x28,1))||(b&&!heap.Contains(b,0x28,1)))return {};
    const auto ptr=Call<uintptr_t>(rt,getter,code);
    if(!ptr||ptr%2)return {};
    const auto& ro=rt.main_nso.rodata;
    const uintptr_t roStart=rt.main.Addr(ro.mem_offset);
    std::u16string name;
    for(size_t i=0;i<=256;++i){
        const auto at=ptr+i*sizeof(uint16_t);
        if(!heap.Contains(at,sizeof(uint16_t),2)&&!InRange(roStart,ro.size,at,sizeof(uint16_t)))return {};
        uint16_t ch=0;std::memcpy(&ch,reinterpret_cast<const void*>(at),sizeof(ch));
        if(!ch){
            if(name.empty()||name==u"?WeaponName?"||name==u"?ProtectorName?"||
               name==u"?AccessoryName?"||name==u"?GoodsName?"||name==u"?ItemName?")return {};
            return name;
        }
        if(i==256||ch<0x20||ch==0x7f)return {};
        name.push_back(static_cast<char16_t>(ch));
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
