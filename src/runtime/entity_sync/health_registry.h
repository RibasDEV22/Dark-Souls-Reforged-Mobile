#pragma once
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <mutex>
#include <vector>
#include "runtime/mimic_runtime_access.h"

namespace dsr::player_mimic::entity_sync {
using namespace runtime_access;
inline constexpr size_t kMaxRows=128, kMaxSlots=4096;
inline std::mutex sampleMutex;
inline std::vector<int32_t> sample;
inline Clock::time_point sampled{};
inline void Clear(){
    std::lock_guard lock(sampleMutex);sample.clear();sampled={};
}
inline std::vector<int32_t> Snapshot(){
    std::lock_guard lock(sampleMutex);
    if(sampled==Clock::time_point{}||Clock::now()-sampled>std::chrono::milliseconds(1500))return {};
    return sample;
}
// Candidate registry ONLY. Group key and secondary identifier are distinct
// identity domains, not proven portable MSB IDs. Never call native setters here.
inline void Capture(const Runtime& rt,const Heap& heap,uintptr_t manager,uintptr_t local,uint32_t map,Clock::time_point now){
    if(rt.main_nso.build_id_hex!=player_reader::kSwitch100BuildId||
       !map||map>0x7fffffffu||!heap.Contains(manager,0x518)||!heap.Contains(local,0x510)||
       heap.Read<uintptr_t>(local)!=rt.main.Addr(0x1b02b20)){Clear();return;}
    std::vector<int32_t> out{int32_t(map),0,0};
    size_t slots=0;
    for(uint32_t group=0;group<29;++group){
        const auto groupAddress=manager+0x430+8*group;
        const auto g=heap.Read<uintptr_t>(groupAddress);
        if(!g)continue;
        if(!heap.Contains(g,0x10)){Clear();return;}
        const auto count=heap.Read<int32_t>(g);
        const auto entries=heap.Read<uintptr_t>(g+8);
        if(count<0||count>2048||slots+size_t(count)>kMaxSlots||
           (count&&!heap.Contains(entries,size_t(count)*0x38))){Clear();return;}
        slots+=size_t(count);
        for(int32_t i=0;i<count;++i){
            const auto actor=heap.Read<uintptr_t>(entries+size_t(i)*0x38);
            if(!actor||actor==local||!heap.Contains(actor,0x510)||
               heap.Read<uintptr_t>(actor)!=rt.main.Addr(0x1b02148))continue;
            ++out[1];
            const int32_t key=int32_t((group<<11)|uint32_t(i));
            const auto nativeKey=heap.Read<int32_t>(actor+0xb4);
            const auto secondary=heap.Read<int32_t>(actor+0x500);
            const auto hp=heap.Read<int32_t>(actor+0x388),maxHp=heap.Read<int32_t>(actor+0x38c);
            if(nativeKey!=key||secondary<0||hp<0||maxHp<=0||maxHp>10000000||hp>maxHp||
               heap.Read<uintptr_t>(entries+size_t(i)*0x38)!=actor||
               heap.Read<uintptr_t>(actor)!=rt.main.Addr(0x1b02148)||
               heap.Read<int32_t>(actor+0xb4)!=key||heap.Read<int32_t>(actor+0x500)!=secondary){
                ++out[2];continue;
            }
            if((out.size()-3)/4>=kMaxRows){Clear();return;}
            out.insert(out.end(),{key,secondary,hp,maxHp});
        }
        if(heap.Read<uintptr_t>(groupAddress)!=g||heap.Read<int32_t>(g)!=count||
           heap.Read<uintptr_t>(g+8)!=entries){Clear();return;}
    }
    std::lock_guard lock(sampleMutex);sample=std::move(out);sampled=now;
}
}
