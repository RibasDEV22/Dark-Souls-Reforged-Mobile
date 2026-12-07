#pragma once
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <mutex>
#include <vector>
#include "runtime/mimic_runtime_access.h"
#include "runtime/entity_sync/health_policy.h"
#include <atomic>
#include <string>

namespace dsr::player_mimic::entity_sync {
using namespace runtime_access;
inline std::mutex sampleMutex;
inline std::vector<int32_t> sample;
inline Clock::time_point sampled{},remoteAt{};
inline Words remote,previousRemote;
inline std::vector<uintptr_t> previousActors;
inline size_t nextActor=0;
inline std::atomic<bool> access{false};
inline std::atomic<unsigned> applied{0},rejected{0},blocked{0};
inline void ClearRemoteLocked(){remote.clear();previousRemote.clear();remoteAt={};}
inline void ClearRemote(){std::lock_guard lock(sampleMutex);ClearRemoteLocked();}
inline void Clear(){
    std::lock_guard lock(sampleMutex);sample.clear();sampled={};previousActors.clear();nextActor=0;ClearRemoteLocked();
}
inline void SetAccess(bool enabled){access=enabled;if(!enabled)ClearRemote();}
inline bool Submit(const int32_t* words,size_t count){
    std::lock_guard lock(sampleMutex);
    if(!words||!count){ClearRemoteLocked();return false;}
    if(!access.load()||count>3+4*kMaxRows){ClearRemoteLocked();return false;}
    Words next(words,words+count);
    if(!Valid(next)||next[0]!=kTrialMap){ClearRemoteLocked();return false;}
    const auto now=Clock::now();
    if(remoteAt==Clock::time_point{}||now-remoteAt>std::chrono::milliseconds(1800))previousRemote.clear();
    else previousRemote=remote;
    remote=std::move(next);remoteAt=now;return true;
}
inline std::string Status(){
    return "\nEntity HP trial · aplicados "+std::to_string(applied.load())+
        " · setter sem convergência "+std::to_string(rejected.load())+
        " · catálogos bloqueados "+std::to_string(blocked.load());
}
inline std::vector<int32_t> Snapshot(){
    std::lock_guard lock(sampleMutex);
    if(sampled==Clock::time_point{}||Clock::now()-sampled>std::chrono::milliseconds(1500))return {};
    return sample;
}
// Experimental setter only after complete matching catalogs and stable local
// instance. Candidate keys are NOT proven portable MSB IDs.
inline void Capture(const Runtime& rt,const Heap& heap,uintptr_t manager,uintptr_t local,uint32_t map,Clock::time_point now,bool trial){
    if(rt.main_nso.build_id_hex!=player_reader::kSwitch100BuildId||
       !map||map>0x7fffffffu||!heap.Contains(manager,0x518)||!heap.Contains(local,0x510)||
       heap.Read<uintptr_t>(local)!=rt.main.Addr(0x1b02b20)){Clear();return;}
    std::vector<int32_t> out{int32_t(map),0,0};
    std::vector<uintptr_t> actors;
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
            out.insert(out.end(),{key,secondary,hp,maxHp});actors.push_back(actor);
        }
        if(heap.Read<uintptr_t>(groupAddress)!=g||heap.Read<int32_t>(g)!=count||
           heap.Read<uintptr_t>(g+8)!=entries){Clear();return;}
    }
    std::lock_guard lock(sampleMutex);
    if(!trial||!access.load()){ClearRemoteLocked();}
    else if(remoteAt!=Clock::time_point{}&&now>=remoteAt&&now-remoteAt<=std::chrono::milliseconds(1500)){
        if(SameCatalog(out,remote)&&SameCatalog(out,previousRemote)&&SameCatalog(out,sample)&&
           actors==previousActors&&TextTarget(rt,rt.main.Addr(0x2cf8cc))){
            unsigned budget=4;
            const size_t rows=(out.size()-3)/4;
            for(size_t visited=0;visited<rows&&budget&&access.load()&&netEnabled.load()&&!netHosting.load();++visited){
                const size_t i=3+4*(nextActor++%rows);
                if(!UniqueSecondary(out,i)||!NonfatalChange(out[i+2],remote[i+2],out[i+3]))continue;
                const auto actor=actors[(i-3)/4];
                const uint32_t key=uint32_t(out[i]),group=key>>11,index=key&0x7ff;
                const auto g=heap.Read<uintptr_t>(manager+0x430+8*group);
                if(!heap.Contains(g,0x10))continue;
                const auto count=heap.Read<int32_t>(g);
                const auto entries=heap.Read<uintptr_t>(g+8);
                if(count<=0||count>2048||index>=uint32_t(count)||!heap.Contains(entries,size_t(count)*0x38)||
                   heap.Read<uintptr_t>(entries+size_t(index)*0x38)!=actor||!heap.Contains(actor,0x510)||
                   actor==local||heap.Read<uintptr_t>(actor)!=rt.main.Addr(0x1b02148)||
                   heap.Read<int32_t>(actor+0xb4)!=out[i]||heap.Read<int32_t>(actor+0x500)!=out[i+1]||
                   heap.Read<int32_t>(actor+0x38c)!=out[i+3]||heap.Read<int32_t>(actor+0x388)!=out[i+2])continue;
                --budget;
                Call(rt,0x2cf8cc,actor,remote[i+2]);
                if(heap.Contains(actor,0x510)&&heap.Read<uintptr_t>(entries+size_t(index)*0x38)==actor&&
                   heap.Read<uintptr_t>(actor)==rt.main.Addr(0x1b02148)&&
                   heap.Read<int32_t>(actor+0xb4)==out[i]&&heap.Read<int32_t>(actor+0x500)==out[i+1]&&
                   heap.Read<int32_t>(actor+0x388)==remote[i+2]){++applied;out[i+2]=remote[i+2];}
                else ++rejected;
            }
        }else ++blocked;
    }else if(remoteAt!=Clock::time_point{}&&now-remoteAt>std::chrono::milliseconds(1500))ClearRemoteLocked();
    previousActors=std::move(actors);sample=std::move(out);sampled=now;
}
}
