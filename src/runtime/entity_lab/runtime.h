// Included only by player_mimic.cpp. Exact Switch 1.0.0, developer-only offline trial.
#pragma once
#include "runtime/entity_lab/catalog_policy.h"
#include "runtime/mimic_runtime_access.h"
#include "common/log.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <optional>
#include <mutex>
#include <vector>

namespace dsr::entity_lab {
using player_mimic::runtime_access::Heap;
using player_mimic::runtime_access::Call;
using player_mimic::runtime_access::Write;
using player_mimic::runtime_access::TextTarget;
using player_mimic::runtime_access::Clock;
using player_mimic::runtime_access::netEnabled;
inline std::atomic<bool> access{false}, armed{false}, installed{false}, scanRequested{false};
inline std::mutex uiMutex;
inline std::recursive_mutex nativeMutex;
inline std::vector<Variant> catalog;
inline std::string status="Entity Lab: aguardando runtime.";
inline std::string lastResult, requestInfo, reservationReport="Nenhum carregamento de grupo interceptado nesta execução.";
inline std::atomic<unsigned> reserveCalls{0},batchCalls{0},cacheCalls{0},reserveSuccess{0},cacheSuccess{0},reserveSkipped{0};
inline std::atomic<unsigned> activeCount{0},retiringCount{0},releasedCount{0};
inline std::atomic<unsigned> localActiveCount{0},localRetiringCount{0},lifecyclePasses{0},nativeTeardowns{0};
inline std::atomic<uint32_t> occupancyMap{0};
inline std::string recycleReport; // protected by uiMutex
inline std::atomic<bool> recycleHook{false};
inline std::string OccupancyReport(){
    auto n=localActiveCount.load();
    return "Entidades do Lab nesta região: "+std::to_string(n)+"/4 | livres="+std::to_string(n<ReserveCount?ReserveCount-n:0)+
        " | removendo="+std::to_string(localRetiringCount.load())+" | total carregado="+std::to_string(activeCount.load())+
        " | vagas liberadas="+std::to_string(releasedCount.load())+
        " | passes="+std::to_string(lifecyclePasses.load())+" | destruições="+std::to_string(nativeTeardowns.load())+
        (recycleHook?"":" | reciclagem de mortos indisponível nesta build");
}
inline std::map<uint32_t,std::string> reservationByMap; // uiMutex, bounded by native maps
inline std::string ReservationCounters(){
    return "Hooks: grupos="+std::to_string(reserveCalls.load())+" lotes="+std::to_string(batchCalls.load())+
        " caches="+std::to_string(cacheCalls.load())+" reservas="+std::to_string(reserveSuccess.load())+
        " caches completos="+std::to_string(cacheSuccess.load())+" ignorados="+std::to_string(reserveSkipped.load());
}
inline void ReservationStatus(std::string s,uint32_t map=0){
    std::lock_guard<std::mutex> l(uiMutex);
    if(map&&(reservationByMap.size()<1024||reservationByMap.count(map)))reservationByMap[map]=s;
    reservationReport=std::move(s);
}
inline std::string ReservationForMap(uint32_t map){
    std::lock_guard<std::mutex> l(uiMutex);auto it=reservationByMap.find(map);
    return it==reservationByMap.end()?"Mapa ainda não observado pelos hooks de reserva.":it->second;
}
inline std::string VariantInfo(const Variant& a){
    return (a.name.empty()?a.label:a.name)+" | "+a.model+" | NPC "+std::to_string(a.npc)
        +" | Think "+std::to_string(a.think)+" | Human "+std::to_string(a.human)
        +" | nameId "+std::to_string(a.nameId)+" | npcType "+std::to_string(a.npcType);
}
struct Request {size_t index; int team,cm; Clock::time_point at;};
inline std::optional<Request> request;
struct BatchRequest {BatchAction action;Clock::time_point at;};
inline std::optional<BatchRequest> batchRequest;
inline bool busy=false;
inline void Status(std::string s){std::lock_guard<std::mutex> l(uiMutex);status=std::move(s);}
inline void Done(std::string s){std::lock_guard<std::mutex> l(uiMutex);lastResult=s;status=std::move(s);busy=false;}
inline void SetAccess(bool allowed){
    access=allowed;
    if(!allowed){armed=false;scanRequested=false;std::lock_guard<std::mutex> l(uiMutex);request.reset();batchRequest.reset();busy=false;}
}
inline bool Arm(){
    if(!access||!installed||netEnabled)return false;
    armed=true;scanRequested=true;
    Status("Preparando catálogo. Volte ao jogo; regiões carregadas offline já recebem capacidade passiva.");
    return true;
}
inline bool Queue(int index,int team,int cm){
    if(!access||!armed||!installed||netEnabled||index<0||!ValidTeam(team)||!ValidDistance(cm))return false;
    std::lock_guard<std::mutex> l(uiMutex);
    if(busy||request||batchRequest||size_t(index)>=catalog.size())return false;
    request=Request{size_t(index),team,cm,Clock::now()};busy=true;
    lastResult.clear();requestInfo=VariantInfo(catalog[size_t(index)]);status="Spawn solicitado: "+requestInfo+"\nVolte ao jogo para executar no frame nativo.";
    return true;
}
inline bool QueueBatch(int action){
    if(!access||!armed||!installed||netEnabled||!ValidBatchAction(action))return false;
    std::lock_guard<std::mutex> l(uiMutex);
    if(batchRequest)return false;
    auto a=static_cast<BatchAction>(action);
    if(a==BatchAction::Clear&&!recycleHook){
        status="Liberar espaço indisponível: hook do ciclo nativo não confirmado nesta build.";
        return false;
    }
    // A bulk command supersedes a not-yet-executed spawn. It may also end
    // the current observation; the actor remains owned in its slot record.
    request.reset();batchRequest=BatchRequest{a,Clock::now()};busy=true;
    requestInfo.clear();lastResult.clear();
    status=a==BatchAction::Clear?"Limpeza solicitada. Volte ao jogo para descarregar as entidades do Lab.":
        "Derrotar todos solicitado. Volte ao jogo para executar no frame nativo.";
    return true;
}
inline std::string Report(){if(!installed)return "Entity Lab: hooks indisponíveis para esta build.";std::lock_guard<std::mutex> l(uiMutex);return status+"\nReserva: "+reservationReport+"\n"+ReservationCounters()+"\n"+OccupancyReport()+(recycleReport.empty()?"":"\nReciclagem: "+recycleReport)+(requestInfo.empty()?"":"\nVariante: "+requestInfo)+(lastResult.empty()||lastResult==status?"":"\nÚltima ação: "+lastResult);}
inline std::string Catalog(){
    std::lock_guard<std::mutex> l(uiMutex);std::string out;
    for(size_t i=0;i<catalog.size();++i){
        const auto& a=catalog[i];char s[112];
        std::snprintf(s,sizeof(s),"%zu\t%s\t%d\t%d\t%d\t%08x\t",i,a.model.c_str(),a.npc,a.think,a.human,a.map);
        out+=s;out+=a.label;out+='\t';out+=a.name;out+='\t';out+=std::to_string(a.nameId);out+='\t';out+=std::to_string(a.npcType);out+='\t';out+=std::to_string(a.entityId);out+='\t';out+=std::to_string(a.noRespawn);out+='\n';
    }
    return out;
}
inline uintptr_t Root(const Runtime& rt,uint64_t offset){
    uintptr_t p=0;std::memcpy(&p,reinterpret_cast<const void*>(rt.main.Addr(offset)),sizeof(p));return p;
}
// 0x751f78 is only a tail call to the selected heap's vtable +0x58.
// The region initializer, MSB parser and character factory use this same
// global heap. Its object can reside in native .data/.bss, unlike its buffers.
inline bool MainData(const Runtime& rt,uintptr_t p,size_t bytes){
    const auto& n=rt.main_nso;
    return p%8==0&&player_reader::InRange(rt.main.Addr(n.data.mem_offset),uint64_t(n.data.size)+n.bss_size,p,bytes);
}
inline bool MainRoData(const Runtime& rt,uintptr_t p,size_t bytes){
    const auto& n=rt.main_nso;
    return p%8==0&&player_reader::InRange(rt.main.Addr(n.rodata.mem_offset),n.rodata.size,p,bytes);
}
struct HeapDispatch {uintptr_t owner=0,allocate=0,release=0;};
inline HeapDispatch NativeAllocator(const Runtime& rt,const Heap& h,std::string& error){
    const auto root=rt.main.Addr(0x2517598);
    if(!MainData(rt,root,8)){error="raiz DLHeap fora do segmento de dados";return {};}
    uintptr_t owner=Root(rt,0x2517598);
    if(!h.Contains(owner,8)&&!MainData(rt,owner,8)){
        error=owner?"objeto DLHeap fora do heap/dados nativos":"DLHeap ainda não inicializado";return {};
    }
    uintptr_t v=0;std::memcpy(&v,reinterpret_cast<const void*>(owner),8);
    if(!MainRoData(rt,v,0x78)&&!MainData(rt,v,0x78)&&!h.Contains(v,0x78)){
        error="vtable DLHeap fora dos segmentos verificáveis";return {};
    }
    uintptr_t alloc=0,release=0;
    std::memcpy(&alloc,reinterpret_cast<const void*>(v+0x58),8);
    std::memcpy(&release,reinterpret_cast<const void*>(v+0x70),8);
    if(!TextTarget(rt,alloc)||!TextTarget(rt,release)){error="métodos DLHeap fora do código nativo";return {};}
    return {owner,alloc,release};
}
inline uintptr_t Alloc(const Runtime& rt,const Heap& h,size_t bytes,std::string* reason=nullptr){
    std::string error;
    if(!bytes||bytes>4*1024*1024){if(reason)*reason="tamanho inválido";return 0;}
    auto a=NativeAllocator(rt,h,error);
    if(!a.owner){if(reason)*reason=error;return 0;}
    // Same virtual dispatch as 0x751f78, verified before invoking it.
    auto ptr=arch::GuestCall<uintptr_t>(reinterpret_cast<const void*>(a.allocate),a.owner,bytes,uintptr_t(8));
    if(!ptr){if(reason)*reason="DLHeap retornou nulo ("+std::to_string(bytes)+" bytes)";return 0;}
    if(!h.Contains(ptr,bytes)){
        arch::GuestCall<void>(reinterpret_cast<const void*>(a.release),a.owner,ptr);
        if(reason)*reason="buffer DLHeap fora do heap/alinhamento ("+std::to_string(bytes)+" bytes)";
        return 0;
    }
    std::memset(reinterpret_cast<void*>(ptr),0,bytes);return ptr;
}
inline void Free(const Runtime& rt,uintptr_t p){if(p)Call(rt,0x751eb0,p);}
inline bool Header(const Heap& h,uintptr_t hdr,int& count){
    if(!h.Contains(hdr,0x20))return false;
    int n=h.Read<int32_t>(hdr+0x10);
    if(n<1||n>MaxParts+1||!h.Contains(hdr+0x18,size_t(n)*8))return false;
    count=n-1;return true;
}
inline uintptr_t Entry(const Heap& h,uintptr_t header,int n,int i){
    return i>=0&&i<n?h.Read<uintptr_t>(header+0x18+size_t(i)*8):0;
}
inline std::string String(const Heap& h,uintptr_t addr,size_t limit=240){
    std::string s;if(!addr)return s;
    for(size_t i=0;i<limit;++i){
        if(!h.Contains(addr+i,1,1))return {};
        char c=h.Read<char>(addr+i);if(!c)return s;
        if(static_cast<unsigned char>(c)<32||static_cast<unsigned char>(c)>126)return {};
        s+=c;
    }
    return {};
}
// The game's own NPC display-name consumers dereference NpcParam row +8
// and call 0x5e98a8. Do not mistake the row ID or MSB part name for nameId.
inline uintptr_t NpcRow(const Runtime& rt,const Heap& h,int npc){
    const auto manager=Root(rt,0x2313a00);
    if(npc<0||!h.Contains(manager,0xb10)||h.Read<int32_t>(manager+6*0x48+0x10)<=0)return 0;
    alignas(8) std::array<uint64_t,2> ref{uint32_t(-1),0};
    Call(rt,0x5fa5a8,ref.data(),uint32_t(npc));
    return h.Contains(ref[1],0x150,1)?uintptr_t(ref[1]):0;
}
inline std::string NativeName(const Runtime& rt,const Heap& h,int32_t nameId){
    if(nameId<=0)return {};
    auto messages=Root(rt,0x2313468);
    if(!h.Contains(messages,0x3c8))return {};
    bool available=false;
    for(auto offset:{0x98,0x3c0}){
        auto fmg=h.Read<uintptr_t>(messages+offset);
        if(!fmg)continue;
        if(!h.Contains(fmg,0x28,4))return {};
        int groups=h.Read<int32_t>(fmg+0xc);
        if(groups<=0||groups>65536||!h.Contains(fmg+0x1c,size_t(groups)*12,4))return {};
        available=true;
    }
    if(!available)return {};
    auto addr=Call<uintptr_t>(rt,0x5e98a8,uint32_t(nameId));
    // Missing-name sentinel lives in main read-only data; only read heap-backed resources.
    std::u16string name;
    for(size_t i=0;i<128;++i){
        if(!h.Contains(addr+i*2,2,2))return {};
        auto ch=h.Read<char16_t>(addr+i*2);
        if(!ch)return CatalogName(name);
        name+=ch;
    }
    return {};
}
inline size_t nameCursor=0;
inline uintptr_t nameManager=0, namePrimary=0, nameFallback=0, nameParamManager=0;
struct NpcMetadata {int32_t nameId=-1,npcType=NpcTypeUnknown,noRespawn=-1;std::string name;};
inline std::map<int,NpcMetadata> namesByNpc;
inline void ResolveNames(const Runtime& rt,const Heap& h){
    auto manager=Root(rt,0x2313468);
    auto pm=Root(rt,0x2313a00);
    if(!h.Contains(pm,0xb10)||h.Read<int32_t>(pm+6*0x48+0x10)<=0)return;
    const bool messagesReady=h.Contains(manager,0x3c8);
    auto primary=messagesReady?h.Read<uintptr_t>(manager+0x3c0):0,
         fallback=messagesReady?h.Read<uintptr_t>(manager+0x98):0;
    if(manager!=nameManager||primary!=namePrimary||fallback!=nameFallback||pm!=nameParamManager){
        nameManager=manager;namePrimary=primary;nameFallback=fallback;nameParamManager=pm;
        nameCursor=0;namesByNpc.clear();
    }
    // Bounded work on the guest frame; no guest calls from the Android UI.
    for(int budget=0;budget<24;++budget){
        int npc;
        {
            std::lock_guard<std::mutex> l(uiMutex);
            if(nameCursor>=catalog.size())return;
            npc=catalog[nameCursor].npc;
        }
        auto found=namesByNpc.find(npc);
        if(found==namesByNpc.end()){
            auto row=NpcRow(rt,h,npc);
            NpcMetadata metadata;
            if(row){
                // 0x2F518C consumes NPC_PARAM_ST +0x12e and branches on
                // boss type 1 / villager type 2. Param schema also defines
                // type 4 as strong enemy. No model or HP heuristics.
                std::memcpy(&metadata.nameId,reinterpret_cast<const void*>(row+8),4);
                const int npcType=h.Read<uint8_t>(row+0x12e);
                if(ValidNpcType(npcType))metadata.npcType=npcType;
                // Regional reset 0x2EC71C/0x2EC81C tests row+0x145 bit 25:
                // byte 0x148 bit 1, the original skip-respawn flag.
                metadata.noRespawn=(h.Read<uint8_t>(row+0x148)&2)?1:0;
                metadata.name=NativeName(rt,h,metadata.nameId);
            }
            found=namesByNpc.emplace(npc,std::move(metadata)).first;
        }
        {
            std::lock_guard<std::mutex> l(uiMutex);
            if(nameCursor>=catalog.size()||catalog[nameCursor].npc!=npc)return;
            catalog[nameCursor].nameId=found->second.nameId;
            catalog[nameCursor].npcType=found->second.npcType;
            catalog[nameCursor].noRespawn=found->second.noRespawn;
            catalog[nameCursor++].name=found->second.name;
        }
    }
}
template<class T,size_t N> inline void Put(std::array<uint8_t,N>& b,size_t offset,T value){
    if(offset+sizeof(T)<=N)std::memcpy(b.data()+offset,&value,sizeof(T));
}
inline bool ReadVariant(const Heap& h,uintptr_t map,int slot,Variant& a,uint32_t requestedMap=0){
    if(!h.Contains(map,0x3b0))return false;
    const int n=h.Read<int32_t>(map+0x1e8),base=h.Read<int32_t>(map+0x1ec);
    const auto rows=h.Read<uintptr_t>(map+0x1f0);
    if(n<1||n>MaxSlots||slot<0||slot>=n||base<0||!h.Contains(rows,size_t(n)*8))return false;
    const auto p=h.Read<uintptr_t>(rows+size_t(slot)*8);
    if(!h.Contains(p,0x78)||h.Read<int32_t>(p+8)!=2)return false;
    const auto c=h.Read<uintptr_t>(p+0x68),t=h.Read<uintptr_t>(p+0x70);
    if(!h.Contains(c,0x10,1)||!h.Contains(t,0x20,1))return false;
    const auto mh=h.Read<uintptr_t>(map+0x30),ph=h.Read<uintptr_t>(map+0x48);
    int models=0,parts=0;if(!Header(h,mh,models)||!Header(h,ph,parts))return false;
    auto m=Entry(h,mh,models,h.Read<int32_t>(p+0x10));
    if(!h.Contains(m,0x20))return false;
    a.model=String(h,h.Read<uintptr_t>(m));a.path=String(h,h.Read<uintptr_t>(m+0x10));
    if(!ModelName(a.model)||a.path.empty())return false;
    a.label=String(h,h.Read<uintptr_t>(p));
    if(a.label.rfind("dsrm_lab_",0)==0)return false;
    a.partPath=String(h,h.Read<uintptr_t>(p+0x18));
    a.npc=h.Read<int32_t>(t+0xc);a.think=h.Read<int32_t>(t+8);a.human=h.Read<int32_t>(t+0x18);
    std::memcpy(&a.entityId,reinterpret_cast<const void*>(c),sizeof(a.entityId));
    a.modelType=h.Read<int32_t>(m+8);a.map=requestedMap?requestedMap:h.Read<uint32_t>(map+0x288);
    if(a.npc<0||a.modelType<0||a.modelType>=9||!a.map)return false;
    std::memcpy(a.part.data(),reinterpret_cast<const void*>(p),a.part.size());
    std::memcpy(a.modelHeader.data(),reinterpret_cast<const void*>(m),a.modelHeader.size());
    // Limit optional data to the current record's known bounds, not to an adjacent NPC.
    size_t cn=0x10,tn=0x20;
    if(t>=c+0x10&&t-c<=a.common.size())cn=t-c;
    if(base+slot+1<parts){
        const auto next=Entry(h,ph,parts,base+slot+1);
        if(next>=t+0x20&&next-t<=a.specific.size())tn=next-t;
    }
    if(!h.Contains(c,cn,1)||!h.Contains(t,tn,1))return false;
    std::memcpy(a.common.data(),reinterpret_cast<const void*>(c),cn);
    std::memcpy(a.specific.data(),reinterpret_cast<const void*>(t),tn);
    return true;
}
inline std::set<std::tuple<std::string,int32_t,int32_t,int32_t,int32_t>> keys;
inline void CaptureMap(const Heap& h,uintptr_t map,uint32_t requestedMap=0){
    if(!h.Contains(map,0x3b0))return;
    const int n=h.Read<int32_t>(map+0x1e8);
    if(n<1||n>MaxSlots)return;
    std::vector<Variant> rows;
    for(int i=0;i<n;++i){Variant a;if(ReadVariant(h,map,i,a,requestedMap))rows.push_back(std::move(a));}
    std::lock_guard<std::mutex> l(uiMutex);
    for(auto& a:rows){
        if(catalog.size()>=MaxCatalog)break;
        auto k=std::make_tuple(a.model,a.npc,a.think,a.human,a.modelType);
        if(keys.insert(k).second)catalog.push_back(std::move(a));
    }
}
// The original controller owns the group and the engine owns every actor.
// We own only supplement tables and descriptors and restore them after group destruction.
struct SlotRecord {
    uintptr_t actor=0;
    int id=-1,modelIndex=-1,group=-1;
    int enemyTeam=-1; // resolved native team for the enemy-hostile intent
    Clock::time_point teamRefreshAt{};
    uint32_t key=0;
    bool occupied=false,seenAlive=false,retiring=false,nativeUnloaded=false,manualRelease=false;
    Clock::time_point deathAt{},absentAt{};
};
inline constexpr std::array<size_t,6> CacheStride{2,24,8,4,2,20};
struct Reservation {
    uintptr_t map=0,group=0,table=0,cache=0;
    int initial=0,used=0,base=0,parts=0,models=0;
    uintptr_t originalParts=0,originalModels=0,originalCategory=0;
    uintptr_t partHeader=0,modelHeader=0,category=0;
    std::array<uintptr_t,9> originalModelCategory{},modelCategory{};
    std::array<int,9> originalModelCount{},addedModelCount{};
    std::array<uintptr_t,ReserveCount> allocations{};
    std::array<uintptr_t,ModelReserveCount> modelAllocations{};
    std::array<SlotRecord,ReserveCount> slots{};
    std::array<std::array<std::array<uint8_t,24>,5>,ReserveCount> cacheDefault{};
    bool defaultsReady=false;
    int Occupied()const{int n=0;for(const auto& x:slots)n+=x.occupied;return n;}
    int FreeSlot()const{std::array<bool,ReserveCount> usedSlots{};for(int i=0;i<ReserveCount;++i)usedSlots[i]=slots[i].occupied;return FirstFree(usedSlots);}
    bool ModelInUse(int index)const{for(const auto& x:slots)if(x.occupied&&x.modelIndex==index)return true;return false;}
    bool shadow=false;
    std::string shadowStorageStatus;
};
inline std::map<uintptr_t,Reservation> reservations;
inline void CountSlots(){
    const Heap h;
    unsigned active=0,retiring=0,local=0,localRetiring=0;
    const auto map=occupancyMap.load();
    for(const auto& [g,r]:reservations){
        const bool here=map&&h.Contains(r.map,0x28c)&&h.Read<uint32_t>(r.map+0x288)==map;
        for(const auto& x:r.slots)if(x.occupied){
            ++active;if(x.retiring)++retiring;
            if(here){++local;if(x.retiring)++localRetiring;}
        }
    }
    activeCount=active;retiringCount=retiring;localActiveCount=local;localRetiringCount=localRetiring;
}
inline void LifecyclePass(double delta,uintptr_t manager);
inline bool CacheValid(const Heap& h,const Reservation& r){
    if(!r.defaultsReady||!h.Contains(r.cache,0x50)||h.Read<uintptr_t>(r.cache+8)!=r.group||
       h.Read<int32_t>(r.cache+0x10)!=r.initial+r.used)return false;
    for(size_t i=0;i<CacheStride.size();++i)if(!h.Contains(h.Read<uintptr_t>(r.cache+0x18+i*8),
        size_t(r.initial+ReserveCount)*CacheStride[i],i==0||i==3||i==4?2:4))return false;
    return true;
}
inline void ResetCache(const Heap& h,const Reservation& r,int index){
    for(size_t i=0;i<5;++i){
        auto p=h.Read<uintptr_t>(r.cache+0x18+i*8)+size_t(r.initial+index)*CacheStride[i];
        std::memcpy(reinterpret_cast<void*>(p),r.cacheDefault[index][i].data(),CacheStride[i]);
    }
}
inline std::vector<uint32_t> scanMaps;
inline size_t scanIndex=0,scanFailed=0;
inline uintptr_t scanResource=0;
inline Clock::time_point scanAt{},scanNext{};
inline bool scanning=false;
inline std::set<uint32_t> indexedMaps;
inline void Restore(const Runtime& rt,Reservation& r){
    const Heap h;
    if(r.shadow){
        // Only restore a map still owned by this exact reservation.
        if(h.Contains(r.map,0x3b0)&&h.Read<uintptr_t>(r.map+0x48)==r.partHeader&&
           h.Read<uintptr_t>(r.map+0x30)==r.modelHeader&&h.Read<uintptr_t>(r.map+0x1f0)==r.category){
            Write(r.map+0x48,r.originalParts);Write(r.map+0x30,r.originalModels);
            Write(r.map+0x1f0,r.originalCategory);Write(r.map+0x1e8,r.initial);
            for(int i=0;i<9;++i)if(r.modelCategory[i]){
                Write(r.map+0x58+size_t(i)*16,r.originalModelCount[i]);
                Write(r.map+0x60+size_t(i)*16,r.originalModelCategory[i]);
            }
        }else{
            // Do not release a table which might still be referenced by a changed native owner.
            LOGW("EntityLab","map ownership changed; retaining supplemental memory until process exit");
            return;
        }
    }
    for(auto p:r.allocations)Free(rt,p);
    for(auto p:r.modelAllocations)Free(rt,p);
    for(auto p:r.modelCategory)Free(rt,p);
    Free(rt,r.partHeader);Free(rt,r.modelHeader);Free(rt,r.category);
}
inline void ReleaseGroup(uintptr_t g,uintptr_t b,uintptr_t c,uintptr_t d,uintptr_t e,uintptr_t f,uintptr_t j,uintptr_t k){
    const auto& rt=GetRuntime();std::lock_guard<std::recursive_mutex> lock(nativeMutex);
    dsr_guest_call8(reinterpret_cast<const void*>(rt.main.Addr(0x2ebf5c)),g,b,c,d,e,f,j,k);
    auto it=reservations.find(g);
    if(it!=reservations.end()){releasedCount+=it->second.Occupied();Restore(rt,it->second);reservations.erase(it);CountSlots();}
}
inline uintptr_t ReleaseGroupIncremental(uintptr_t g,uintptr_t n,uintptr_t c,uintptr_t d,uintptr_t e,uintptr_t f,uintptr_t j,uintptr_t k){
    const auto& rt=GetRuntime();std::lock_guard<std::recursive_mutex> lock(nativeMutex);
    auto result=dsr_guest_call8(reinterpret_cast<const void*>(rt.main.Addr(0x2ec664)),g,n,c,d,e,f,j,k);
    if(result&1){
        auto it=reservations.find(g);
        if(it!=reservations.end()){releasedCount+=it->second.Occupied();Restore(rt,it->second);reservations.erase(it);CountSlots();}
    }
    return result;
}
// Snapshot of an original parsed MSB before any Lab descriptor is published.
// Called under nativeMutex. The game owns the original table and all actors.
inline std::optional<Reservation> InspectReservation(const Heap& h,uintptr_t g,uintptr_t map,std::string& error){
    if(!h.Contains(g,0x18)||!h.Contains(map,0x3b0)){error="grupo ou MSB fora do heap";return {};}
    Reservation r;r.map=map;r.group=g;
    r.initial=h.Read<int32_t>(map+0x1e8);r.base=h.Read<int32_t>(map+0x1ec);
    r.originalParts=h.Read<uintptr_t>(map+0x48);r.originalModels=h.Read<uintptr_t>(map+0x30);
    r.originalCategory=h.Read<uintptr_t>(map+0x1f0);
    if(!ValidCount(r.initial)){error="contagem NPC inválida: "+std::to_string(r.initial);return {};}
    if(!Header(h,r.originalParts,r.parts)){error="cabeçalho PARTS inválido";return {};}
    if(!Header(h,r.originalModels,r.models)){error="cabeçalho MODEL inválido";return {};}
    if(r.base<0||r.base>r.parts-r.initial||r.parts+ReserveCount>MaxParts||r.models+ModelReserveCount>MaxParts||
       !h.Contains(r.originalCategory,size_t(r.initial)*8)){
        error="categoria/base PARTS inválida: NPC="+std::to_string(r.initial)+" base="+std::to_string(r.base)+
            " PARTS="+std::to_string(r.parts)+" MODEL="+std::to_string(r.models);return {};
    }
    return r;
}
// Native 0x5e2b84 builds category views into the global PARTS table;
// category-2 is an alias at base+0x18, not an independent array. Revalidate
// the live views before copying; do not dereference a stale snapshot.
inline bool ValidateOriginalShadow(const Heap& h,Reservation& r,std::string& error){
    auto bad=[&](const std::string& why){error=why;return false;};
    if(!h.Contains(r.map,0x3b0))return bad("MSB fora do heap");
    auto liveParts=h.Read<uintptr_t>(r.map+0x48),liveModels=h.Read<uintptr_t>(r.map+0x30);
    auto liveCategory=h.Read<uintptr_t>(r.map+0x1f0);
    int pc=0,mc=0;
    if(!Header(h,liveParts,pc))return bad("PARTS: cabeçalho inválido");
    if(!Header(h,liveModels,mc))return bad("MODEL: cabeçalho inválido");
    const int n=h.Read<int32_t>(r.map+0x1e8),base=h.Read<int32_t>(r.map+0x1ec);
    if(n!=r.initial||base!=r.base||pc!=r.parts||mc!=r.models){
        return bad("geometria mudou: NPC="+std::to_string(n)+"/"+std::to_string(r.initial)+
            " base="+std::to_string(base)+"/"+std::to_string(r.base)+
            " PARTS="+std::to_string(pc)+"/"+std::to_string(r.parts)+
            " MODEL="+std::to_string(mc)+"/"+std::to_string(r.models));
    }
    if(!ValidShadowLayout(n,base,pc,mc)||!h.Contains(liveCategory,size_t(n)*8))
        return bad("intervalo da categoria NPC inválido");
    if(liveCategory!=liveParts+0x18+size_t(base)*8)
        return bad("categoria NPC não aponta para a visão nativa de PARTS");
    if(String(h,h.Read<uintptr_t>(liveParts+8))!="PARTS_PARAM_ST"||
       String(h,h.Read<uintptr_t>(liveModels+8))!="MODEL_PARAM_ST")
        return bad("identidade de PARTS/MODEL divergente");
    // A region's native views can be republished before the first spawn.
    // Only adopt an equivalent, fully validated layout; its logical indices
    // and the group's reserved capacity must remain exactly the same.
    const bool changed=liveParts!=r.originalParts||liveModels!=r.originalModels||liveCategory!=r.originalCategory;
    if(changed){
        for(int i=0;i<n;++i){
            auto part=h.Read<uintptr_t>(liveCategory+size_t(i)*8);
            if(!h.Contains(part,0x78)||h.Read<int32_t>(part+8)!=2)
                return bad("visão NPC republicada com descritor inválido no slot "+std::to_string(i));
            if(!h.Contains(r.table+size_t(i)*0x38,0x38))
                return bad("grupo mudou durante republicação");
            auto actor=h.Read<uintptr_t>(r.table+size_t(i)*0x38);
            if(actor&&(!h.Contains(actor,0x98)||h.Read<uintptr_t>(actor+0x88)!=r.map||
                       h.Read<int32_t>(actor+0x90)!=base+i))
                return bad("ator nativo não corresponde à visão republicada no slot "+std::to_string(i));
        }
        LOGI("EntityLab","equivalent native MSB views republished before shadow; refreshing snapshot");
        r.originalParts=liveParts;r.originalModels=liveModels;r.originalCategory=liveCategory;
    }
    return true;
}
// Preallocate during native regional finalization, but do not publish any
// table or logical counts until an authorized offline spawn needs them.
inline bool EnsureShadowStorage(const Runtime& rt,const Heap& h,Reservation& r,std::string& error){
    if(r.partHeader&&r.modelHeader&&r.category)return true;
    auto failed=[&](const char* name,const std::string& reason){
        Free(rt,r.partHeader);Free(rt,r.modelHeader);Free(rt,r.category);
        r.partHeader=r.modelHeader=r.category=0;error=std::string(name)+": "+reason;return false;
    };
    std::string why;
    r.partHeader=Alloc(rt,h,ShadowHeaderBytes(r.parts),&why);
    if(!r.partHeader)return failed("alocação PARTS",why);
    r.modelHeader=Alloc(rt,h,ModelShadowHeaderBytes(r.models),&why);
    if(!r.modelHeader)return failed("alocação MODEL",why);
    r.category=Alloc(rt,h,ShadowCategoryBytes(r.initial),&why);
    if(!r.category)return failed("alocação categoria NPC",why);
    return true;
}
inline void TrackReservation(const Heap& h,Reservation r,const char* source){
    uint32_t id=h.Read<uint32_t>(r.map+0x288);
    const int initial=r.initial;
    reservations.emplace(r.group,std::move(r));++reserveSuccess;
    ReservationStatus(std::string(source)+": "+std::to_string(initial)+" NPCs nativos + "+
        std::to_string(ReserveCount)+" slots ocultos; aguardando caches.",id);
    LOGI("EntityLab","%s: reserve %d hidden slots, map=%08x",source,ReserveCount,id);
}
inline void ReserveGroup(uintptr_t g,uintptr_t map,uintptr_t c,uintptr_t d,uintptr_t e,uintptr_t f,uintptr_t j,uintptr_t k){
    const auto& rt=GetRuntime();const Heap h;
    std::lock_guard<std::recursive_mutex> lock(nativeMutex);
    ++reserveCalls;
    const auto call=[&]{dsr_guest_call8(reinterpret_cast<const void*>(rt.main.Addr(0x2ebffc)),g,map,c,d,e,f,j,k);};
    const auto id=h.Contains(map,0x28c)?h.Read<uint32_t>(map+0x288):0;
    const auto skip=[&](std::string why){++reserveSkipped;ReservationStatus("Inicializador: "+std::move(why),id);call();};
    // Runtime initialization installs this hook before the guest starts.
    // Java authorization arrives later, so access/armed must NOT gate storage
    // reservation. Offline construction publishes only the original count.
    if(!CanReservePassive(installed.load(),netEnabled.load())){skip("runtime indisponível ou sessão online");return;}
    if(!h.Contains(g,0x18)||!h.Contains(map,0x3b0)){skip("grupo/MSB inválido");return;}
    if(h.Read<int32_t>(g)!=0||reservations.count(g)){skip("grupo já inicializado/rastreado");return;}
    std::string error;auto r=InspectReservation(h,g,map,error);
    if(!r){skip(error);return;}
    const int n=r->initial;
    // The native allocator sees a larger count only inside its constructor.
    // Restore count before the native actor batches see the map.
    Write(map+0x1e8,n+ReserveCount);call();Write(map+0x1e8,n);
    auto entries=h.Read<uintptr_t>(g+8);
    if(h.Read<int32_t>(g)!=n+ReserveCount){
        // A failed extra allocation must not remove the region's original enemies.
        ++reserveSkipped;ReservationStatus("Alocação extra recusada; repetindo inicializador com contagem original.",id);
        call();return;
    }
    Write(g,n);
    if(!h.Contains(entries,size_t(n+ReserveCount)*0x38)){
        ++reserveSkipped;ReservationStatus("Tabela reservada fora do heap verificável; mantendo contagem original.",id);return;
    }
    r->table=entries;TrackReservation(h,std::move(*r),"Reserva passiva no inicializador");
}
// Native region loader 0x31c330 calls 0x2ec0e0 in batches, before final
// registration (0x31c394). Retry reservation on the first batch only.
// Never relocate an existing actor's slot or a published group.
inline bool GroupPublished(const Heap& h,uintptr_t manager,uintptr_t g){
    if(!h.Contains(manager,0x518))return true;
    for(int i=0;i<29;++i)if(h.Read<uintptr_t>(manager+0x430+size_t(i)*8)==g)return true;
    return false;
}
inline bool AllZeroSlots(const Heap& h,uintptr_t entries,int n){
    if(!ValidCount(n)||!h.Contains(entries,size_t(n)*0x38))return false;
    const auto ptr=reinterpret_cast<const uint8_t*>(entries);
    return std::all_of(ptr,ptr+size_t(n)*0x38,[](uint8_t v){return v==0;});
}
inline bool ReserveBeforeConstruction(uintptr_t g,uintptr_t map,uint32_t group,int first,int count){
    const auto& rt=GetRuntime();const Heap h;
    std::lock_guard<std::recursive_mutex> lock(nativeMutex);++batchCalls;
    const auto call=[&](){return Call<bool>(rt,0x2ec0e0,g,map,group,first,count);};
    if(!CanReservePassive(installed.load(),netEnabled.load())||first!=0||reservations.count(g))return call();
    const auto id=h.Contains(map,0x28c)?h.Read<uint32_t>(map+0x288):0;
    std::string error;auto r=InspectReservation(h,g,map,error);
    if(!r){++reserveSkipped;ReservationStatus("Primeiro lote: "+error,id);return call();}
    auto manager=Root(rt,0x22cf620),entries=h.Read<uintptr_t>(g+8);
    if(group>=29||h.Read<int32_t>(g)!=r->initial||
       !CanReserveBeforeActors(r->initial,first,GroupPublished(h,manager,g),AllZeroSlots(h,entries,r->initial))){
        ++reserveSkipped;ReservationStatus("Primeiro lote: grupo já publicado, slots não vazios ou contagem divergente; não realocado.",id);return call();
    }
    auto expanded=Alloc(rt,h,size_t(r->initial+ReserveCount)*0x38);
    if(!expanded){++reserveSkipped;ReservationStatus("Primeiro lote: alocação de fallback recusada.",id);return call();}
    // Verify the native owner again before publishing the replacement.
    if(h.Read<uintptr_t>(g+8)!=entries||h.Read<int32_t>(g)!=r->initial||
       GroupPublished(h,manager,g)||!AllZeroSlots(h,entries,r->initial)){
        Free(rt,expanded);++reserveSkipped;ReservationStatus("Primeiro lote: grupo mudou durante a reserva; cancelado.",id);return call();
    }
    Write(g+8,expanded);Free(rt,entries);
    r->table=expanded;TrackReservation(h,std::move(*r),"Reserva de fallback antes do primeiro ator");
    return call();
}
inline void ReserveCache(uintptr_t cache,uintptr_t manager,uintptr_t group){
    const auto& rt=GetRuntime();const Heap h;std::lock_guard<std::recursive_mutex> lock(nativeMutex);++cacheCalls;
    auto it=reservations.find(group);
    if(!installed||it==reservations.end()||!h.Contains(cache,0x50)||
       h.Read<uintptr_t>(group+8)!=it->second.table){Call(rt,0x2faadc,cache,manager,group);return;}
    auto& r=it->second;int visible=h.Read<int32_t>(group);
    const auto id=h.Contains(r.map,0x28c)?h.Read<uint32_t>(r.map+0x288):0;
    if(visible!=r.initial+r.used){
        ReservationStatus("Cache: contagem visível divergente.",id);Call(rt,0x2faadc,cache,manager,group);return;
    }
    Write(group,r.initial+ReserveCount);Call(rt,0x2faadc,cache,manager,group);Write(group,visible);
    if(h.Read<int32_t>(cache+0x10)==r.initial+ReserveCount){
        Write(cache+0x10,visible);
        constexpr size_t stride[]={2,24,8,4,2,20};
        bool complete=true;
        for(size_t i=0;i<6;++i){
            auto ptr=h.Read<uintptr_t>(cache+0x18+i*8);
            complete&=h.Contains(ptr,size_t(r.initial+ReserveCount)*stride[i],i==0||i==3||i==4?2:4);
        }
        if(complete&&h.Read<uintptr_t>(cache+8)==group){
            r.cache=cache;++cacheSuccess;
            // Snapshot native defaults before any hidden slot is made visible.
            if(!r.used){
                for(int j=0;j<ReserveCount;++j)for(size_t i=0;i<5;++i){
                    auto p=h.Read<uintptr_t>(cache+0x18+i*8)+size_t(r.initial+j)*CacheStride[i];
                    std::memcpy(r.cacheDefault[j][i].data(),reinterpret_cast<const void*>(p),CacheStride[i]);
                }
                r.defaultsReady=true;
            }
            if(!r.shadow&&CanReservePassive(installed.load(),netEnabled.load())){
                std::string error;
                if(ValidateOriginalShadow(h,r,error)&&EnsureShadowStorage(rt,h,r,error))
                    r.shadowStorageStatus="tabelas temporárias pré-alocadas";
                else r.shadowStorageStatus="pré-alocação: "+error;
            }
            ReservationStatus("Reserva completa: "+std::to_string(r.initial)+" NPCs nativos, "+std::to_string(ReserveCount-r.Occupied())+
                " slots livres. "+r.shadowStorageStatus,id);
            return;
        }
    }
    // Do not expose extra logical capacity if any of the six native caches failed.
    Write(cache+0x10,visible);r.cache=0;r.defaultsReady=false;
    ReservationStatus("Cache nativo não confirmou todos os buffers extra.",id);
}
// Only the constructor call which knows the true slot gets a translated base.
inline thread_local uintptr_t factoryMap=0;
inline thread_local int factorySlot=-1,factoryBase=-1;
inline uintptr_t Factory(uintptr_t obj,uintptr_t existing,uintptr_t entry,uint32_t group,uintptr_t map,uint32_t slot){
    const auto& rt=GetRuntime();std::lock_guard<std::recursive_mutex> lock(nativeMutex);
    auto oldMap=factoryMap;int oldSlot=factorySlot,oldBase=factoryBase;
    factoryMap=map;factorySlot=int(slot);factoryBase=-1;
    for(const auto& item:reservations){
        const auto& r=item.second;
        if(r.map==map&&r.shadow&&int(slot)>=r.initial&&int(slot)<r.initial+ReserveCount&&
           entry==r.table+size_t(slot)*0x38){
            factoryBase=GlobalPart(r.base,r.initial,r.parts,int(slot))-int(slot);break;
        }
    }
    auto actor=Call<uintptr_t>(rt,0x2e990c,obj,existing,entry,group,map,slot);
    factoryMap=oldMap;factorySlot=oldSlot;factoryBase=oldBase;return actor;
}
inline int CategoryBase(uintptr_t map,uint32_t cat){
    if(cat==2&&map==factoryMap&&factorySlot>=0&&factoryBase>=0)return factoryBase;
    return Call<int>(GetRuntime(),0x5e4c78,map,cat);
}
inline uint32_t ReverseKey(uintptr_t manager,uintptr_t actor){
    const auto& rt=GetRuntime();const Heap h;std::lock_guard<std::recursive_mutex> lock(nativeMutex);
    if(h.Contains(actor,0xb8)){
        for(const auto& [g,r]:reservations)if(r.shadow&&h.Read<uintptr_t>(actor+0x88)==r.map){
            int slot=SlotFromPart(r.base,r.initial,r.parts,r.used,h.Read<int32_t>(actor+0x90));
            if(slot>=r.initial&&h.Contains(r.table,size_t(r.initial+r.used)*0x38)&&
               h.Read<uintptr_t>(r.table+size_t(slot)*0x38)==actor)return h.Read<uint16_t>(actor+0xb4);
        }
    }
    return Call<uint32_t>(rt,0x324554,manager,actor);
}
inline bool Install(Runtime& rt){
    struct Site{uint64_t pc,target;const void* hook;};
    std::vector<Site> sites={
        {0x31c30c,0x2ebffc,reinterpret_cast<const void*>(&ReserveGroup)},
        {0x2fb938,0x2faadc,reinterpret_cast<const void*>(&ReserveCache)},
        {0x31c1cc,0x2ebf5c,reinterpret_cast<const void*>(&ReleaseGroup)},
        {0x32071c,0x2ebf5c,reinterpret_cast<const void*>(&ReleaseGroup)},
        {0x320724,0x2ebf5c,reinterpret_cast<const void*>(&ReleaseGroup)},
        {0x2ec168,0x2e990c,reinterpret_cast<const void*>(&Factory)},
        {0x2ec8e8,0x2e990c,reinterpret_cast<const void*>(&Factory)},
        {0x2e9af0,0x5e4c78,reinterpret_cast<const void*>(&CategoryBase)},
        {0x2e9bf4,0x5e4c78,reinterpret_cast<const void*>(&CategoryBase)},
        {0x315a54,0x324554,reinterpret_cast<const void*>(&ReverseKey)},
        {0x315a6c,0x324554,reinterpret_cast<const void*>(&ReverseKey)},
        {0x315b8c,0x324554,reinterpret_cast<const void*>(&ReverseKey)},
        {0x3171c0,0x324554,reinterpret_cast<const void*>(&ReverseKey)},
        {0x3171d8,0x324554,reinterpret_cast<const void*>(&ReverseKey)}
    };
    const auto expected=[](const Site& s){return uint32_t(0x94000000u|((uint64_t(int64_t(s.target)-int64_t(s.pc))>>2)&0x3ffffffu));};
    // 0x31cadc is the incremental regional unload wrapper; find its one exact
    // call to 0x2ec664 instead of guessing the instruction position.
    std::optional<Site> incremental;
    for(uint64_t pc=0x31cadc;pc<0x31cb38;pc+=4){
        Site site{pc,0x2ec664,reinterpret_cast<const void*>(&ReleaseGroupIncremental)};
        if(!TextTarget(rt,rt.main.Addr(pc)))return false;
        uint32_t ins=0;std::memcpy(&ins,reinterpret_cast<const void*>(rt.main.Addr(pc)),4);
        if(ins==expected(site)){if(incremental)return false;incremental=site;}
    }
    if(!incremental){LOGW("EntityLab","incremental release call unavailable");return false;}
    sites.push_back(*incremental);
    // Independent pre-actor fallback; a missed initial reservation must not
    // silently leave every subsequent spawn without capacity.
    std::optional<Site> firstBatch;
    for(uint64_t pc=0x31c330;pc<0x31c38c;pc+=4){
        Site site{pc,0x2ec0e0,reinterpret_cast<const void*>(&ReserveBeforeConstruction)};
        if(!TextTarget(rt,rt.main.Addr(pc)))return false;
        uint32_t ins=0;std::memcpy(&ins,reinterpret_cast<const void*>(rt.main.Addr(pc)),4);
        if(ins==expected(site)){if(firstBatch)return false;firstBatch=site;}
    }
    // Optional verified fallback: the primary reservation still works if the
    // call site is absent on a different build. Never guess a replacement.
    if(firstBatch)sites.push_back(*firstBatch);
    else LOGW("EntityLab","first actor batch hook unavailable; using initializer only");

    for(const auto& s:sites){
        if(!TextTarget(rt,rt.main.Addr(s.pc))||!TextTarget(rt,rt.main.Addr(s.target)))return false;
        uint32_t ins=0;std::memcpy(&ins,reinterpret_cast<const void*>(rt.main.Addr(s.pc)),4);
        if(ins!=expected(s)){LOGW("EntityLab","unexpected call at %llx",(unsigned long long)s.pc);return false;}
    }
    for(const auto& s:sites){std::string why;if(!rt.main.HookCall(s.pc,expected(s),s.hook,&why)){
        LOGW("EntityLab","hook failed: %s",why.c_str());return false;}}
    // Ghidra registers: raw d0 (preserved by double) and manager x0.
    // Only the two original state-machine passes in this exact world update.
    // Failure leaves existing spawning intact; never install a guessed call.
    std::vector<Site> lifecycle;
    for(uint64_t pc=0x34b06c;pc<0x34b4f8;pc+=4){
        if(!TextTarget(rt,rt.main.Addr(pc)))break;
        Site site{pc,0x322c60,reinterpret_cast<const void*>(&LifecyclePass)};
        uint32_t ins=0;std::memcpy(&ins,reinterpret_cast<const void*>(rt.main.Addr(pc)),4);
        if(ins==expected(site))lifecycle.push_back(site);
    }
    if(lifecycle.size()==2&&TextTarget(rt,rt.main.Addr(0x322c60))&&TextTarget(rt,rt.main.Addr(0x2ec528))){
        bool ok=true;
        for(const auto& site:lifecycle){std::string why;if(!rt.main.HookCall(site.pc,expected(site),site.hook,&why)){
            LOGW("EntityLab","lifecycle hook failed: %s",why.c_str());ok=false;break;}}
        recycleHook=ok;
    }
    installed=true;
    ReservationStatus(firstBatch?"Hooks de reserva e primeiro lote instalados; aguardando carregamento nativo.":
        "Hook do inicializador instalado; fallback do primeiro lote indisponível.");
    Status("Entity Lab: reserva passiva offline ativa; prepare o catálogo.");return true;
}
inline bool BuildShadow(const Runtime& rt,const Heap& h,Reservation& r,std::string& error){
    if(!h.Contains(r.map,0x3b0)){error="MSB fora do heap";return false;}
    if(r.shadow){
        if(h.Read<uintptr_t>(r.map+0x48)!=r.partHeader||h.Read<uintptr_t>(r.map+0x30)!=r.modelHeader||
           h.Read<uintptr_t>(r.map+0x1f0)!=r.category||h.Read<int32_t>(r.map+0x1e8)!=r.initial+r.used){
            error="shadow existente perdeu posse das tabelas/contagem";return false;
        }
        return true;
    }
    for(const auto& [g,other]:reservations)if(g!=r.group&&other.map==r.map&&other.shadow){
        error="MSB já pertence a outro shadow ativo";return false;
    }
    if(!ValidateOriginalShadow(h,r,error))return false;
    if(!EnsureShadowStorage(rt,h,r,error)){
        if(!r.shadowStorageStatus.empty())error+=" | "+r.shadowStorageStatus;
        return false;
    }
    // Recheck after guest allocation before copying/publishing any pointer.
    if(!ValidateOriginalShadow(h,r,error))return false;
    std::memcpy(reinterpret_cast<void*>(r.partHeader),reinterpret_cast<const void*>(r.originalParts),0x18+size_t(r.parts+1)*8);
    std::memcpy(reinterpret_cast<void*>(r.modelHeader),reinterpret_cast<const void*>(r.originalModels),0x18+size_t(r.models+1)*8);
    if(r.initial)std::memcpy(reinterpret_cast<void*>(r.category),reinterpret_cast<const void*>(r.originalCategory),size_t(r.initial)*8);
    for(int i=0;i<9;++i){
        r.originalModelCount[i]=h.Read<int32_t>(r.map+0x58+size_t(i)*16);
        r.originalModelCategory[i]=h.Read<uintptr_t>(r.map+0x60+size_t(i)*16);
    }
    Write(r.map+0x48,r.partHeader);Write(r.map+0x30,r.modelHeader);Write(r.map+0x1f0,r.category);r.shadow=true;
    r.shadowStorageStatus="shadow publicado";
    return true;
}
struct alignas(8) Blob {
    std::array<uint8_t,0x78> part{};
    std::array<uint8_t,0x20> common{};
    std::array<uint8_t,0x60> specific{};
    char partName[48]{},partPath[256]{};
};
struct alignas(8) ModelBlob {
    std::array<uint8_t,0x20> model{};
    char modelName[16]{},modelPath[256]{};
};
struct Append {
    uintptr_t blob=0,part=0,script=0,oldScript=0,oldPart=0,modelBlob=0,oldModel=0;
    int modelIndex=-1,modelType=-1,oldModels=0,oldScriptCount=0;
    int index=-1,modelLocal=-1;
    bool newModel=false,replaceModel=false;
    int id=-1;
};
inline std::atomic<uint32_t> serial{1};
inline bool Prepare(const Runtime& rt,const Heap& h,Reservation& r,const Variant& a,
                    const std::array<float,4>& p,float yaw,uintptr_t controller,int group,int index,Append& ap,std::string& error){
    auto fail=[&](const char* stage){error=stage;return false;};
    if(!BuildShadow(rt,h,r,error)){error="shadow: "+error;return false;}
    const int slot=r.initial+index,partIndex=r.parts+index,cat=a.modelType;
    ap.index=index;
    if(index<0||index>=ReserveCount||index>r.used||r.slots[index].occupied||cat<0||cat>=9)return fail("slot ou categoria de modelo inválidos");
    int mc=0,pc=0;
    if(!Header(h,r.modelHeader,mc)||!Header(h,r.partHeader,pc)||pc!=r.parts+r.used||mc<r.models||mc>r.models+ModelReserveCount)return fail("cabeçalhos PARTS/MODEL ou contagem divergente");
    if(index<r.used){
        ap.oldPart=r.allocations[index];
        if(!h.Contains(ap.oldPart,sizeof(Blob))||h.Read<int32_t>(ap.oldPart+offsetof(Blob,common))!=-1||Entry(h,r.partHeader,pc,partIndex)!=ap.oldPart||
           h.Read<uintptr_t>(r.category+size_t(slot)*8)!=ap.oldPart)return fail("PARTS reciclado perdeu posse");
    }
    int added=0;
    for(int c=0;c<9;++c){
        int n=r.addedModelCount[c];if(n<0||n>ReserveCount)return fail("contagem da categoria MODEL inválida");
        added+=n;
        if(n&&(!h.Contains(r.modelCategory[c],size_t(r.originalModelCount[c]+ReserveCount)*8)||
            h.Read<uintptr_t>(r.map+0x60+size_t(c)*16)!=r.modelCategory[c]||
            h.Read<int32_t>(r.map+0x58+size_t(c)*16)!=r.originalModelCount[c]+n))
            return fail("categoria MODEL suplementar perdeu posse");
    }
    if(mc!=r.models+added)return fail("contagem MODEL suplementar divergente");
    ap.oldModels=mc;ap.modelType=cat;
    for(int i=0;i<mc;++i){
        auto m=Entry(h,r.modelHeader,mc,i);
        if(h.Contains(m,0x20)&&h.Read<int32_t>(m+8)==cat&&String(h,h.Read<uintptr_t>(m))==a.model&&String(h,h.Read<uintptr_t>(m+0x10))==a.path){
            ap.modelIndex=i;break;
        }
    }
    if(ap.modelIndex<0){
        const int orig=r.originalModelCount[cat];
        const auto ptr=r.originalModelCategory[cat];
        if(orig<0||orig>MaxParts||(orig&&!h.Contains(ptr,size_t(orig)*8)))return fail("categoria de modelo: contagem/ponteiro inválido");
        if(!r.modelCategory[cat]){
            std::string why;auto table=Alloc(rt,h,size_t(orig+ReserveCount)*8,&why);
            if(!table){error="alocação da categoria de modelo: "+why;return false;}
            if(orig)std::memcpy(reinterpret_cast<void*>(table),reinterpret_cast<const void*>(ptr),size_t(orig)*8);
            r.modelCategory[cat]=table;
        }
        for(int i=r.models;i<mc;++i){
            auto m=Entry(h,r.modelHeader,mc,i);
            if(!h.Contains(m,sizeof(ModelBlob))||m!=r.modelAllocations[i-r.models]||
               h.Read<int32_t>(m+8)!=cat||r.ModelInUse(i))continue;
            int local=h.Read<int32_t>(m+0xc);
            if(local<orig||local>=orig+r.addedModelCount[cat]||
               h.Read<uintptr_t>(r.modelCategory[cat]+size_t(local)*8)!=m)continue;
            ap.replaceModel=true;ap.modelIndex=i;ap.oldModel=m;ap.modelLocal=local;break;
        }
        if(!ap.replaceModel){
            if(r.addedModelCount[cat]>=ReserveCount||mc>=r.models+ModelReserveCount)return fail("capacidade MODEL suplementar esgotada");
            ap.newModel=true;ap.modelIndex=mc;ap.modelLocal=orig+r.addedModelCount[cat];
        }
    }
    // Native script table is sorted by signed entity ID (8-byte rows: ID/key).
    ap.oldScriptCount=h.Read<int32_t>(controller+0x70);ap.oldScript=h.Read<uintptr_t>(controller+0x78);
    if(!ValidScriptCount(ap.oldScriptCount,r.initial,r.used)||
       (ap.oldScriptCount&&!h.Contains(ap.oldScript,size_t(ap.oldScriptCount)*8,4)))return fail("tabela de scripts: contagem/ponteiro inválido");
    int last=INT32_MIN;
    for(int i=0;i<ap.oldScriptCount;++i){
        int id=h.Read<int32_t>(ap.oldScript+size_t(i)*8);
        if(id<last)return fail("tabela de scripts fora de ordem");
        if(h.Read<uint32_t>(ap.oldScript+size_t(i)*8+4)==NativeKey(group,slot))return fail("slot ainda possui registro de script");
        last=id;
    }
    // Don't reuse an original script/part identity. The test range is private to this process.
    for(int tries=0;tries<64;++tries){
        auto next=serial.fetch_add(1);if(next>0xfffffu)return fail("faixa EntityID esgotada");
        int candidate=int(0x6e000000u|next);
        bool present=false;
        for(int j=0;j<ap.oldScriptCount&&!present;++j)present=h.Read<int32_t>(ap.oldScript+size_t(j)*8)==candidate;
        for(int i=0;i<pc&&!present;++i){
            auto q=Entry(h,r.partHeader,pc,i);
            if(h.Contains(q,0x70)){
                auto c=h.Read<uintptr_t>(q+0x68);
                if(h.Contains(c,4,4)&&h.Read<int32_t>(c)==candidate)present=true;
            }
        }
        if(!present){ap.id=candidate;break;}
    }
    if(ap.id<0)return fail("EntityID exclusivo indisponível");
    std::string why;
    ap.blob=Alloc(rt,h,sizeof(Blob),&why);
    if(!ap.blob){error="alocação descritor: "+why;return false;}
    ap.script=Alloc(rt,h,size_t(ap.oldScriptCount+1)*8,&why);
    if(!ap.script){Free(rt,ap.blob);ap.blob=0;error="alocação tabela de scripts: "+why;return false;}
    if(ap.newModel||ap.replaceModel){
        ap.modelBlob=Alloc(rt,h,sizeof(ModelBlob),&why);
        if(!ap.modelBlob){Free(rt,ap.blob);Free(rt,ap.script);ap.blob=ap.script=0;error="alocação MODEL: "+why;return false;}
        ModelBlob model;model.model=a.modelHeader;
        std::snprintf(model.modelName,sizeof(model.modelName),"%s",a.model.c_str());
        std::snprintf(model.modelPath,sizeof(model.modelPath),"%s",a.path.c_str());
        Put(model.model,0,ap.modelBlob+offsetof(ModelBlob,modelName));
        Put(model.model,0x0c,int32_t(ap.modelLocal));
        Put(model.model,0x10,ap.modelBlob+offsetof(ModelBlob,modelPath));
        std::memcpy(reinterpret_cast<void*>(ap.modelBlob),&model,sizeof(model));
    }
    Blob b;b.part=a.part;b.common=a.common;b.specific=a.specific;
    std::snprintf(b.partName,sizeof(b.partName),"dsrm_lab_%08x",unsigned(ap.id));
    std::snprintf(b.partPath,sizeof(b.partPath),"%s",a.partPath.c_str());
    // Match local draw/display groups without modifying any original actor/descriptor.
    float best=1e30f;uintptr_t nearest=0;
    for(int i=0;i<r.initial;++i){
        auto q=h.Read<uintptr_t>(r.originalCategory+size_t(i)*8);
        if(!h.Contains(q,0x78))continue;
        auto pos=h.Read<std::array<float,3>>(q+0x20);
        float dx=pos[0]-p[0],dy=pos[1]-p[1],dz=pos[2]-p[2],d=dx*dx+dy*dy+dz*dz;
        if(std::isfinite(d)&&d<best){best=d;nearest=q;}
    }
    if(nearest)std::memcpy(b.part.data()+0x44,reinterpret_cast<const void*>(nearest+0x44),0x24);
    Put(b.part,0x00,ap.blob+offsetof(Blob,partName));Put(b.part,0x08,int32_t(2));
    Put(b.part,0x0c,int32_t(slot));Put(b.part,0x10,int32_t(ap.modelIndex));
    Put(b.part,0x18,ap.blob+offsetof(Blob,partPath));Put(b.part,0x20,std::array<float,3>{p[0],p[1],p[2]});
    Put(b.part,0x2c,std::array<float,3>{0,yaw,0});
    Put(b.part,0x68,ap.blob+offsetof(Blob,common));Put(b.part,0x70,ap.blob+offsetof(Blob,specific));
    Put(b.common,0,int32_t(ap.id));
    Put(b.specific,0x08,a.think);Put(b.specific,0x0c,a.npc);
    Put(b.specific,0x10,int32_t(-1)); // don't import foreign talk/script binding
    Put(b.specific,0x14,int32_t(0)); // no foreign platoon binding
    Put(b.specific,0x18,a.human);
    Put(b.specific,0x1c,int32_t(-1)); // never import collision index of source map
    std::memset(b.specific.data()+0x20,0xff,16); // native move-point indices unset
    std::memcpy(reinterpret_cast<void*>(ap.blob),&b,sizeof(b));ap.part=ap.blob+offsetof(Blob,part);
    int insert=0;
    while(insert<ap.oldScriptCount&&h.Read<int32_t>(ap.oldScript+size_t(insert)*8)<ap.id)++insert;
    if(insert)std::memcpy(reinterpret_cast<void*>(ap.script),reinterpret_cast<const void*>(ap.oldScript),size_t(insert)*8);
    if(insert<ap.oldScriptCount)std::memcpy(reinterpret_cast<void*>(ap.script+size_t(insert+1)*8),reinterpret_cast<const void*>(ap.oldScript+size_t(insert)*8),size_t(ap.oldScriptCount-insert)*8);
    Write(ap.script+size_t(insert)*8,int32_t(ap.id));
    Write(ap.script+size_t(insert)*8+4,NativeKey(group,slot));
    // Reuse a retired supplemental index without shifting any native rows.
    if(index==r.used){
        const auto sentinel=h.Read<uintptr_t>(r.partHeader+0x18+size_t(pc)*8);
        Write(r.partHeader+0x18+size_t(pc+1)*8,sentinel);Write(r.partHeader+0x10,pc+2);
        Write(r.map+0x1e8,slot+1);
    }
    Write(r.partHeader+0x18+size_t(partIndex)*8,ap.part);
    Write(r.category+size_t(slot)*8,ap.part);
    if(ap.newModel){
        const auto ms=h.Read<uintptr_t>(r.modelHeader+0x18+size_t(mc)*8);
        Write(r.modelHeader+0x18+size_t(mc+1)*8,ms);Write(r.modelHeader+0x10,mc+2);
        Write(r.map+0x60+size_t(cat)*16,r.modelCategory[cat]);
        Write(r.map+0x58+size_t(cat)*16,ap.modelLocal+1);
    }
    if(ap.newModel||ap.replaceModel){
        Write(r.modelHeader+0x18+size_t(ap.modelIndex)*8,ap.modelBlob);
        Write(r.modelCategory[cat]+size_t(ap.modelLocal)*8,ap.modelBlob);
    }
    return true;
}
inline void Rollback(const Runtime& rt,const Heap& h,Reservation& r,Append& a){
    if(!a.blob)return;
    const int pc=r.parts+a.index,slot=r.initial+a.index;
    if(a.index==r.used){
        Write(r.partHeader+0x18+size_t(pc)*8,h.Read<uintptr_t>(r.partHeader+0x18+size_t(pc+1)*8));
        Write(r.partHeader+0x10,pc+1);Write(r.map+0x1e8,slot);
    }else Write(r.partHeader+0x18+size_t(pc)*8,a.oldPart);
    Write(r.category+size_t(slot)*8,a.oldPart);
    const int cat=a.modelType;
    if(a.newModel){
        const int mc=a.oldModels;
        Write(r.modelHeader+0x18+size_t(mc)*8,h.Read<uintptr_t>(r.modelHeader+0x18+size_t(mc+1)*8));
        Write(r.modelHeader+0x10,mc+1);Write(r.modelCategory[cat]+size_t(a.modelLocal)*8,uintptr_t(0));
        Write(r.map+0x58+size_t(cat)*16,a.modelLocal);
        if(!r.addedModelCount[cat])Write(r.map+0x60+size_t(cat)*16,r.originalModelCategory[cat]);
    }else if(a.replaceModel){
        Write(r.modelHeader+0x18+size_t(a.modelIndex)*8,a.oldModel);
        Write(r.modelCategory[cat]+size_t(a.modelLocal)*8,a.oldModel);
    }
    Free(rt,a.blob);Free(rt,a.script);Free(rt,a.modelBlob);a={};
}
inline uintptr_t Virtual(const Runtime& rt,const Heap& h,uintptr_t actor,size_t offset){
    const auto v=h.Read<uintptr_t>(actor);
    if(v!=rt.main.Addr(0x1b02148)&&v!=rt.main.Addr(0x1b02b20))return 0;
    uintptr_t fn=0;std::memcpy(&fn,reinterpret_cast<const void*>(v+offset),8);
    return TextTarget(rt,fn)?fn:0;
}
// Only the still-registered regional owner can retire a supplemental actor.
// Both actor pointers are inspected: +8 is the temporary backup used by the
// incremental native map teardown, not a freed slot.
// The world configuration pointer (manager+8) is borrowed, not allocated
// by the character manager. Native lookup reads its +0x18 directly; allow the
// same verified readable regions as the native heap owner, including NSO data.
inline bool NativeReadable(const Runtime& rt,const Heap& h,uintptr_t p,size_t n){
    return h.Contains(p,n)||MainData(rt,p,n)||MainRoData(rt,p,n);
}
inline bool NativeWritable(const Runtime& rt,const Heap& h,uintptr_t p,size_t n){
    return h.Contains(p,n)||MainData(rt,p,n);
}
inline const char* OwnerFailure(const Runtime& rt,const Heap& h,uintptr_t manager,const Reservation& r,int group){
    if(manager!=Root(rt,0x22cf620)||!h.Contains(manager,0x548))return "manager";
    if(h.Read<int32_t>(manager+0x544)!=0)return "reset nativo";
    if(group<0||group>=29||!h.Contains(r.group,0x18)||r.group<0x48||
       !h.Contains(r.group-0x48,0xe0)||h.Read<uintptr_t>(r.group+8)!=r.table)return "grupo/tabela";
    if(h.Read<int32_t>(r.group)!=r.initial+r.used||h.Read<int32_t>(r.group+0x10)!=0||
       h.Read<uintptr_t>(manager+0x430+size_t(group)*8)!=r.group||
       !h.Contains(r.table,size_t(r.initial+ReserveCount)*0x38))return "registro/contagem do grupo";
    if(!CacheValid(h,r))return "cache";
    if(!r.shadow||!h.Contains(r.map,0x3b0)||h.Read<uintptr_t>(r.map+0x48)!=r.partHeader||
       h.Read<uintptr_t>(r.map+0x30)!=r.modelHeader||h.Read<uintptr_t>(r.map+0x1f0)!=r.category||
       h.Read<int32_t>(r.map+0x1e8)!=r.initial+r.used)return "MSB";
    const auto ctx=h.Read<uintptr_t>(r.group-0x48+8);
    if(!h.Contains(ctx,0x59)||!h.Read<uint8_t>(ctx+0x58)||h.Read<int32_t>(ctx+0x20)!=group||
       h.Read<uintptr_t>(ctx+0x28)!=r.map)return "contexto";
    const auto groups=h.Read<uintptr_t>(manager+8),caches=h.Read<uintptr_t>(manager+0x518);
    if(!NativeReadable(rt,h,groups,0x1c))return "configuração de regiões";
    int32_t n=0;std::memcpy(&n,reinterpret_cast<const void*>(groups+0x18),sizeof(n));
    if(n<0||int64_t(group)>=int64_t(n)+2)return "limite do registro";
    if(!h.Contains(caches,0x10+size_t(group+1)*8)||group>=h.Read<int32_t>(caches+8)||
       h.Read<uintptr_t>(caches+0x10+size_t(group)*8)!=r.cache)return "registro do cache";
    return nullptr;
}
inline bool LiveOwner(const Runtime& rt,const Heap& h,uintptr_t manager,const Reservation& r,int group){
    return !OwnerFailure(rt,h,manager,r,group);
}
inline bool ActorIdentity(const Runtime& rt,const Heap& h,const Reservation& r,int i,uintptr_t a){
    const auto& x=r.slots[i];auto p=r.table+size_t(r.initial+i)*0x38;
    return x.occupied&&a&&h.Read<uintptr_t>(p)==a&&!h.Read<uintptr_t>(p+8)&&h.Contains(a,0x540)&&
        (h.Read<uintptr_t>(a)==rt.main.Addr(0x1b02148)||h.Read<uintptr_t>(a)==rt.main.Addr(0x1b02b20))&&
        h.Read<uint32_t>(a+8)==x.key&&h.Read<uintptr_t>(a+0x18)==p&&
        h.Read<uintptr_t>(a+0x88)==r.map&&h.Read<int32_t>(a+0x90)==r.parts+i&&
        h.Read<uint32_t>(a+0xb4)==CompactKey(x.group,r.initial+i);
}
inline bool SameActor(const Runtime& rt,const Heap& h,const Reservation& r,int i){
    return ActorIdentity(rt,h,r,i,r.slots[i].actor);
}
inline bool Gone(const Heap& h,const SlotRecord& x,uintptr_t p){
    return x.actor&&!h.Read<uintptr_t>(p)&&!h.Read<uintptr_t>(p+8);
}
// Script rows belong to the regional controller. Delete only our exact
// ID/key, never reorder or change native actor slot indices.
inline bool ScriptRow(const Heap& h,const Reservation& r,int i,int& row){
    auto ctl=r.group-0x48;const auto& x=r.slots[i];
    int n=h.Read<int32_t>(ctl+0x70);auto p=h.Read<uintptr_t>(ctl+0x78);
    if(!ValidScriptCount(n,r.initial,r.used)||(n&&!h.Contains(p,size_t(n)*8,4)))return false;
    row=-1;int last=INT32_MIN;
    for(int j=0;j<n;++j){
        int id=h.Read<int32_t>(p+size_t(j)*8);auto key=h.Read<uint32_t>(p+size_t(j)*8+4);
        if(id<last)return false;
        last=id;
        if(id==x.id||key==x.key){
            if(id!=x.id||key!=x.key||row!=-1)return false;
            row=j;
        }
    }
    return true;
}
inline bool RetireEligible(const Heap& h,const SlotRecord& x,uintptr_t p){
    // Distinguish explicit native disable from ordinary visibility streaming.
    return x.manualRelease||(x.seenAlive&&h.Read<int32_t>(x.actor+0x38c)>0&&
        (h.Read<int32_t>(x.actor+0x388)<=0||
         ((h.Read<uint8_t>(p+0x20)&1)&&h.Read<int32_t>(p+0x10)==0&&h.Read<int32_t>(p+0x14)==0)));
}
inline bool OwnDescriptor(const Heap& h,const Reservation& r,int i){
    int pc=0;auto part=r.allocations[i];
    return Header(h,r.partHeader,pc)&&pc==r.parts+r.used&&
        h.Contains(r.category,size_t(r.initial+ReserveCount)*8)&&h.Contains(part,sizeof(Blob))&&
        h.Read<uintptr_t>(r.category+size_t(r.initial+i)*8)==part&&
        Entry(h,r.partHeader,pc,r.parts+i)==part&&
        h.Read<int32_t>(part+offsetof(Blob,common))==r.slots[i].id;
}
// Native regional reset can reconstruct a character via 0x2EC81C.
// Re-associate only the exact supplemental descriptor, script ID/key, and
// registered actor. Never adopt a native/original slot, or an unload backup.
inline bool ReconcileActor(const Runtime& rt,const Heap& h,uintptr_t manager,Reservation& r,int i){
    if(SameActor(rt,h,r,i))return true;
    auto& x=r.slots[i];auto a=h.Read<uintptr_t>(r.table+size_t(r.initial+i)*0x38);
    int row=-1;
    if(!ActorIdentity(rt,h,r,i,a)||!OwnDescriptor(h,r,i)||!ScriptRow(h,r,i,row)||row<0||
       Call<uintptr_t>(rt,0x323b58,manager,x.key)!=a)return false;
    x.actor=a;x.nativeUnloaded=false;x.seenAlive=false;x.deathAt={};x.absentAt={};
    x.retiring=x.manualRelease;
    return true;
}
inline bool FinishRelease(const Runtime& rt,const Heap& h,uintptr_t manager,Reservation& r,int i){
    auto& x=r.slots[i];auto p=r.table+size_t(r.initial+i)*0x38;
    if(!LiveOwner(rt,h,manager,r,x.group)||!x.occupied||h.Read<uintptr_t>(p)||h.Read<uintptr_t>(p+8)||
       Call<uintptr_t>(rt,0x323b58,manager,x.key))return false;
    int row=-1;if(!ScriptRow(h,r,i,row))return false;
    auto part=r.allocations[i];
    if(!OwnDescriptor(h,r,i))return false;
    if(row>=0){
        const auto ctl=r.group-0x48;int n=h.Read<int32_t>(ctl+0x70);auto table=h.Read<uintptr_t>(ctl+0x78);
        std::memmove(reinterpret_cast<void*>(table+size_t(row)*8),reinterpret_cast<const void*>(table+size_t(row+1)*8),size_t(n-row-1)*8);
        Write(ctl+0x70,n-1);
    }
    // Keep the dormant descriptor address until a new spawn replaces it.
    // The native PARTS high-water mark never shrinks or shifts.
    Write(part+offsetof(Blob,common),int32_t(-1));
    ResetCache(h,r,i);++releasedCount;
    LOGI("EntityLab","released id=%d group=%d slot=%d",x.id,x.group,r.initial+i);
    x={};CountSlots();
    ReservationStatus("NPCs no mapa alvo: "+std::to_string(r.initial)+
        " | slots livres="+std::to_string(ReserveCount-r.Occupied())+" | vaga liberada pelo ciclo nativo",h.Read<uint32_t>(r.map+0x288));
    return true;
}
// Finalize at the native pass boundary. A later general frame can already
// have a new desired state from streaming, so waiting for Tick alone loses
// the state-0 window and leaves the logical reservation occupied indefinitely.
inline bool FinalizeUnloaded(const Runtime& rt,const Heap& h,uintptr_t manager,Reservation& r,int i){
    auto& x=r.slots[i];auto p=r.table+size_t(r.initial+i)*0x38;
    if(!x.retiring||!x.nativeUnloaded||!LiveOwner(rt,h,manager,r,x.group)||!SameActor(rt,h,r,i)||
       h.Read<int32_t>(p+0x10)!=0||h.Read<int32_t>(p+0x14)!=0)return false;
    int row=-1;
    if(!ScriptRow(h,r,i,row)||!OwnDescriptor(h,r,i)||
       !NativeWritable(rt,h,Root(rt,0x22cf670),0xf8)||
       !NativeWritable(rt,h,Root(rt,0x22cadc8),0x38)||!TextTarget(rt,rt.main.Addr(0x2ec528))||
       Call<uintptr_t>(rt,0x323b58,manager,x.key)!=x.actor)return false;
    // Native single-slot destructor: clears both pointers and slot state.
    dsr_guest_call8(reinterpret_cast<const void*>(rt.main.Addr(0x2ec528)),r.group,r.initial+i,0,0,0,0,0,0);
    ++nativeTeardowns;
    if(FinishRelease(rt,h,manager,r,i))return true;
    LOGW("EntityLab","native teardown pending final slot verification");
    return false;
}
inline void LifecyclePass(double delta,uintptr_t manager){
    const auto& rt=GetRuntime();
    if(!recycleHook||!retiringCount||!access||!armed||netEnabled){Call(rt,0x322c60,delta,manager);return;}
    const Heap h;
    std::lock_guard<std::recursive_mutex> lock(nativeMutex);
    ++lifecyclePasses;
    for(auto& [g,r]:reservations)for(int i=0;i<r.used;++i){
        auto& x=r.slots[i];if(!x.occupied||!x.retiring||!LiveOwner(rt,h,manager,r,x.group)||!ReconcileActor(rt,h,manager,r,i))continue;
        if(!x.retiring)continue; // a reconstructed, non-manual actor is no longer dead
        int row=-1;
        if(!OwnDescriptor(h,r,i)||!ScriptRow(h,r,i,row)||
           Call<uintptr_t>(rt,0x323b58,manager,x.key)!=x.actor)continue;
        auto p=r.table+size_t(r.initial+i)*0x38;
        if(!RetireEligible(h,x,p)){x.retiring=x.nativeUnloaded=false;x.deathAt={};continue;}
        Write(p+0x14,int32_t(0));
        // 0x323D44 -> 0x2FBE44 -> 0x2FAEF8 reads this signed cache flag.
        Write(h.Read<uintptr_t>(r.cache+0x18)+size_t(r.initial+i)*2,uint16_t(0xffff));
    }
    Call(rt,0x322c60,delta,manager);
    // The native group iterator has returned; do not destroy an actor while
    // the state machine or its iterator still has the actor on its stack.
    for(auto& [g,r]:reservations)for(int i=0;i<r.used;++i){
        auto& x=r.slots[i];if(!x.occupied||!x.retiring||!LiveOwner(rt,h,manager,r,x.group)||!SameActor(rt,h,r,i))continue;
        auto p=r.table+size_t(r.initial+i)*0x38;
        x.nativeUnloaded=h.Read<int32_t>(p+0x10)==0&&h.Read<int32_t>(p+0x14)==0;
        if(x.nativeUnloaded)FinalizeUnloaded(rt,h,manager,r,i);
    }
    CountSlots();
}
inline void CollectRecyclable(const Runtime& rt,const Heap& h,uintptr_t manager){
    if(!activeCount)return;
    const auto now=Clock::now();
    for(auto& [g,r]:reservations)for(int i=0;i<r.used;++i){
        auto& x=r.slots[i];if(!x.occupied||!LiveOwner(rt,h,manager,r,x.group))continue;
        auto p=r.table+size_t(r.initial+i)*0x38;
        if(Gone(h,x,p)){
            // A disappearing actor may temporarily be moved to the backup.
            // Require stable absence and native lookup failure.
            if(Call<uintptr_t>(rt,0x323b58,manager,x.key)){x.absentAt={};continue;}
            if(x.absentAt==Clock::time_point{})x.absentAt=now;
            if(now-x.absentAt>=std::chrono::milliseconds(500))FinishRelease(rt,h,manager,r,i);
            continue;
        }
        x.absentAt={};
        if(!ReconcileActor(rt,h,manager,r,i))continue;
        const int hp=h.Read<int32_t>(x.actor+0x388),maxHp=h.Read<int32_t>(x.actor+0x38c);
        if(hp>0&&maxHp>0&&h.Read<int32_t>(p+0x10)==2)x.seenAlive=true;
        if(!RetireEligible(h,x,p)){x.deathAt={};x.retiring=x.nativeUnloaded=false;continue;}
        if(x.deathAt==Clock::time_point{})x.deathAt=now;
        if(!RetirementDue(x.manualRelease,true,now-x.deathAt>=std::chrono::seconds(6),recycleHook.load()))continue;
        x.retiring=true;
        // Fallback for a pass that has already unloaded but could not finish
        // earlier (for example a temporary ownership/registration transition).
        FinalizeUnloaded(rt,h,manager,r,i);
    }
    CountSlots();
}
inline void UpdateRecycleReport(const Runtime& rt,const Heap& h,uintptr_t manager){
    static Clock::time_point next{};
    const auto now=Clock::now();if(now<next)return;next=now+std::chrono::milliseconds(500);
    std::string report;
    for(const auto& [g,r]:reservations)for(int i=0;i<r.used;++i){
        const auto& x=r.slots[i];if(!x.occupied||!x.retiring)continue;
        if(!report.empty())report+=" | ";
        report+="g"+std::to_string(x.group)+"/s"+std::to_string(r.initial+i)+": ";
        if(auto why=OwnerFailure(rt,h,manager,r,x.group)){report+=why;continue;}
        auto p=r.table+size_t(r.initial+i)*0x38;
        if(h.Read<uintptr_t>(p+8)){report+="backup nativo";continue;}
        if(!h.Read<uintptr_t>(p)){report+="confirmando ausência";continue;}
        if(!SameActor(rt,h,r,i)){report+="identidade do ator";continue;}
        int row=-1;
        if(!OwnDescriptor(h,r,i)){report+="descritor";continue;}
        if(!ScriptRow(h,r,i,row)){report+="scripts";continue;}
        if(!NativeWritable(rt,h,Root(rt,0x22cf670),0xf8)||!NativeWritable(rt,h,Root(rt,0x22cadc8),0x38)){
            report+="gerenciadores do destrutor";continue;
        }
        report+="estado="+std::to_string(h.Read<int32_t>(p+0x10))+" alvo="+
            std::to_string(h.Read<int32_t>(p+0x14))+" confirmado="+std::to_string(int(x.nativeUnloaded));
    }
    if(report.empty()&&!retiringCount&&releasedCount)report="nenhuma remoção pendente";
    std::lock_guard<std::mutex> l(uiMutex);recycleReport=std::move(report);
}
inline bool BulkTarget(const Runtime& rt,const Heap& h,uintptr_t manager,const Reservation& r,int i){
    if(i<0||i>=r.used||i>=ReserveCount)return false;
    const auto& x=r.slots[i];int row=-1;
    return x.occupied&&LiveOwner(rt,h,manager,r,x.group)&&
        SameActor(rt,h,r,i)&&OwnDescriptor(h,r,i)&&ScriptRow(h,r,i,row)&&
        x.actor!=h.Read<uintptr_t>(manager+0x60)&&Call<uintptr_t>(rt,0x323b58,manager,x.key)==x.actor;
}
inline bool NativeDefeatReady(const Runtime& rt,const Heap& h,uintptr_t actor,uintptr_t slot){
    if(!TextTarget(rt,rt.main.Addr(0x2cf8cc))||!Virtual(rt,h,actor,0x158)||
       h.Read<int32_t>(slot+0x10)!=2||h.Read<int32_t>(actor+0x38c)<=0)return false;
    const auto c=h.Read<uintptr_t>(actor+0x48);
    if(!h.Contains(c,0x48))return false;
    const auto status=h.Read<uintptr_t>(c+0x40),effects=h.Read<uintptr_t>(actor+0x248);
    return (!status||h.Contains(status,0xa1))&&(!effects||h.Contains(effects,0x24));
}
inline void ExecuteBatch(const Runtime& rt,const Heap& h,uintptr_t manager,BatchAction action){
    int affected=0,already=0,skipped=0;
    const auto now=Clock::now();
    for(auto& [g,r]:reservations)for(int i=0;i<r.used;++i){
        auto& x=r.slots[i];if(!x.occupied)continue;
        if(action==BatchAction::Clear){
            if(!recycleHook){++skipped;continue;}
            // Queue intent for every occupied Lab record, even if the native
            // owner is temporarily resetting, streaming, or using its backup.
            // This writes only Lab bookkeeping. Every actual native mutation
            // still requires exact owner, descriptor, and actor verification.
            if(x.manualRelease)++already;else ++affected;
            x.manualRelease=true;x.retiring=true;
            if(x.deathAt==Clock::time_point{})x.deathAt=now;
            continue;
        }
        if(!BulkTarget(rt,h,manager,r,i)){++skipped;continue;}
        auto slot=r.table+size_t(r.initial+i)*0x38;
        if(x.retiring||x.manualRelease){++skipped;continue;}
        if(h.Read<int32_t>(x.actor+0x388)<=0&&h.Read<int32_t>(x.actor+0x38c)>0){++already;continue;}
        if(!NativeDefeatReady(rt,h,x.actor,slot)){++skipped;continue;}
        // Exact native HP setter (x0 actor, w1 HP), also used by the game
        // with HP zero. Its invulnerability/protection checks remain intact.
        Call(rt,0x2cf8cc,x.actor,int32_t(0));
        if(BulkTarget(rt,h,manager,r,i)&&h.Read<int32_t>(x.actor+0x388)<=0){
            x.seenAlive=true;if(x.deathAt==Clock::time_point{})x.deathAt=now;++affected;
        }else ++skipped;
    }
    CountSlots();
    if(action==BatchAction::Clear){
        Done("Liberar espaço: "+std::to_string(affected)+" entidades marcadas para remoção | "+
            std::to_string(already)+" já removendo | "+std::to_string(skipped)+" não verificadas.\n"+
            "A vaga retorna somente após o jogo confirmar a remoção.");
    }else{
        Done("Derrotar todos: "+std::to_string(affected)+" derrotadas | "+std::to_string(already)+
            " já derrotadas | "+std::to_string(skipped)+" não prontas/protegidas.\n"+
            "Mortes e reciclagem seguem o ciclo nativo.");
    }
    LOGI("EntityLab","batch action=%d affected=%d already=%d skipped=%d",int(action),affected,already,skipped);
}
inline bool ApplyTeam(const Runtime& rt,const Heap& h,uintptr_t actor,int team){
    if(team==TeamDefault)return true;
    if(!ValidNativeTeam(team)||!Virtual(rt,h,actor,0x110)||h.Read<int32_t>(actor+0xb0)==5||
       Call<bool>(rt,0x2d4ac0,actor))return false;
    const auto c=h.Read<uintptr_t>(actor+0x48);
    if(!h.Contains(c,0x260))return false;
    Write(actor+0xb0,int32_t(team));Call(rt,0x2c3e84,c+0x248);
    return h.Read<int32_t>(actor+0xb0)==team;
}
inline EnemyAllyTeam ResolveEnemyAlly(const Runtime& rt,const Heap& h,uintptr_t manager){
    const auto& data=rt.main_nso.data;
    const auto attack=rt.main.Addr(0x1b053e8),hostile=rt.main.Addr(0x1b05551);
    if(!player_reader::InRange(rt.main.Addr(data.mem_offset),data.size,attack,NativeRelationBytes)||
       !player_reader::InRange(rt.main.Addr(data.mem_offset),data.size,hostile,NativeRelationBytes)||
       !TextTarget(rt,rt.main.Addr(0x2d46f4))||!h.Contains(manager,0x68))return {};
    auto player=h.Read<uintptr_t>(manager+0x60);
    if(!h.Contains(player,0x540)||h.Read<uintptr_t>(player)!=rt.main.Addr(0x1b02b20)||
       !NormalPlayerTeam(Call<int>(rt,0x2d46f4,player)))return {};
    return SelectEnemyAlly(reinterpret_cast<const uint8_t*>(attack),reinterpret_cast<const uint8_t*>(hostile));
}
inline void MaintainEnemyAllies(const Runtime& rt,const Heap& h,uintptr_t manager){
    if(!activeCount)return;
    auto now=Clock::now();
    for(auto& [g,r]:reservations)for(int i=0;i<r.used;++i){
        auto& x=r.slots[i];
        if(!x.occupied||!x.seenAlive||x.retiring||x.enemyTeam<0||now<x.teamRefreshAt)continue;
        x.teamRefreshAt=now+std::chrono::milliseconds(500);
        if(!LiveOwner(rt,h,manager,r,x.group)||!SameActor(rt,h,r,i))continue;
        auto slot=r.table+size_t(r.initial+i)*0x38;
        if(h.Read<int32_t>(slot+0x10)!=2||h.Read<int32_t>(x.actor+0x388)<=0)continue;
        if(h.Read<int32_t>(x.actor+0xb0)==x.enemyTeam)continue;
        // A native initialization/streaming refresh can restore the base
        // NpcParam team. Reapply only our owned actor's verified selection.
        // Do not remove special-effect overrides or bypass protected teams.
        auto resolved=ResolveEnemyAlly(rt,h,manager);
        if(resolved.team!=x.enemyTeam)continue;
        const int effective=Call<int>(rt,0x2d46f4,x.actor);
        if(effective!=h.Read<int32_t>(x.actor+0xb0))continue;
        if(ApplyTeam(rt,h,x.actor,x.enemyTeam))
            LOGI("EntityLab","enemy-ally team restored id=%d team=%d",x.id,x.enemyTeam);
    }
}
struct Observation {
    uintptr_t group=0,actor=0,table=0,map=0,manager=0,controller=0;
    int slot=0,id=0,team=-1;
    uint32_t key=0;
    Clock::time_point deadline{};
    bool enemyAlly=false,bossHostile=false;
};
inline std::optional<Observation> observing;
inline void Observe(const Runtime& rt,const Heap& h,uint32_t selected){
    if(!observing)return;
    auto o=*observing;auto it=reservations.find(o.group);
    const auto live=h.Contains(o.manager,0x68)?h.Read<uintptr_t>(o.manager+0x60):0;
    const auto region=h.Contains(live,0x330)?h.Read<uintptr_t>(live+0x328):0;
    const auto descriptor=h.Contains(region,0x18)?h.Read<uintptr_t>(region+0x10):0;
    if(h.Contains(descriptor,0x28c))selected=h.Read<uint32_t>(descriptor+0x288);
    if(!access||netEnabled||it==reservations.end()||!h.Contains(o.map,0x3b0)||
       it->second.table!=o.table||!h.Contains(o.group,0x18)||h.Read<uintptr_t>(o.group+8)!=o.table||
       (selected&&h.Read<uint32_t>(o.map+0x288)!=selected)||!h.Contains(o.table+size_t(o.slot)*0x38,0x38)||
       h.Read<uintptr_t>(o.table+size_t(o.slot)*0x38)!=o.actor||
       !h.Contains(o.actor,0x540)||h.Read<uint32_t>(o.actor+8)!=o.key){
        observing.reset();Done("Observação encerrada: entidade/mapa mudou. O ciclo de vida permanece nativo.");return;
    }
    auto loader=h.Read<uintptr_t>(o.actor+0x30);
    auto data=h.Contains(loader,0x40)?h.Read<uintptr_t>(loader+0x28):0;
    bool ready=h.Contains(data,0xf8)&&h.Read<uint8_t>(data+0xd6);
    auto component=h.Read<uintptr_t>(o.actor+0x48);
    auto transform=h.Contains(component,0x28)?h.Read<uintptr_t>(component+0x20):0;
    // The engine indexes EntityID through the controller's sorted ID/key
    // table, not the actor's +0x280 field (initialized to -1 by ChrIns).
    const bool registered=h.Contains(o.manager,0x1e18)&&h.Contains(o.controller,0x80)&&
        Call<uint32_t>(rt,0x31cd00,o.controller,o.id)==o.key&&
        Call<uintptr_t>(rt,0x323b58,o.manager,o.key)==o.actor;
    if(ready&&registered&&h.Contains(transform,0x20)&&h.Read<int32_t>(o.actor+0x38c)>0){
        if(h.Read<int32_t>(o.actor+0x388)>0){
            int index=o.slot-it->second.initial;
            if(index>=0&&index<ReserveCount&&it->second.slots[index].actor==o.actor)it->second.slots[index].seenAlive=true;
        }
        bool faction=ApplyTeam(rt,h,o.actor,o.team);
        int actual=h.Read<int32_t>(o.actor+0xb0);char line[200];
        std::snprintf(line,sizeof(line),"Entity Lab: ator novo confirmado | ID %d | key %08x | slot %d | HP %d/%d | equipe %d%s",
            o.id,o.key,o.slot,h.Read<int32_t>(o.actor+0x388),h.Read<int32_t>(o.actor+0x38c),actual,faction?"":" (facção não confirmada)");
        std::string result=line;
        if(o.enemyAlly){
            const int effective=Call<int>(rt,0x2d46f4,o.actor);
            result+="\nHostil aos inimigos: ";
            result+=(faction&&effective==o.team?"facção nativa confirmada":"facção efetiva não confirmada");
            result+=" | desejada="+std::to_string(o.team)+" efetiva="+std::to_string(effective)+
                " | inimigos comuns: matrizes OK | bosses: "+(o.bossHostile?"matrizes OK":"não confirmado");
        }
        observing.reset();Done(result);return;
    }
    if(Clock::now()>o.deadline){
        char detail[240];std::snprintf(detail,sizeof(detail),"Ator registrado, confirmação incompleta: recursos=%d registro=%d transform=%d HP=%d/%d | slot=%d ID=%d key=%08x",
            int(ready),int(registered),int(h.Contains(transform,0x20)),h.Read<int32_t>(o.actor+0x388),h.Read<int32_t>(o.actor+0x38c),o.slot,o.id,o.key);
        observing.reset();Done(detail);
    }
}
inline void Spawn(const Runtime& rt,const Heap& h,uintptr_t manager,uint32_t currentMap,
                  uintptr_t writer,uint32_t handle,const std::array<float,4>& position,
                  const std::array<float,4>& rotation,const Request& req,const Variant& a){
    Reservation* target=nullptr;int group=-1;uintptr_t ctl=0;
    const auto local=h.Read<uintptr_t>(manager+0x60);
    const auto region=h.Contains(local,0x330)?h.Read<uintptr_t>(local+0x328):0;
    const auto localMap=h.Contains(region,0x18)?h.Read<uintptr_t>(region+0x10):0;
    const bool exactLocal=h.Contains(localMap,0x28c)&&h.Read<uint32_t>(localMap+0x288)!=0;
    if(exactLocal)currentMap=h.Read<uint32_t>(localMap+0x288);
    int matching=0, contextMismatch=0, registryMismatch=0;
    for(auto& [g,r]:reservations){
        if(!h.Contains(r.map,0x3b0)||h.Read<uint32_t>(r.map+0x288)!=currentMap||
           (exactLocal&&r.map!=localMap))continue;
        ++matching;
        if(!h.Contains(g,0x18)||h.Read<uintptr_t>(g+8)!=r.table||g<0x48||!h.Contains(g-0x48,0xe0)){++contextMismatch;continue;}
        auto c=g-0x48,ctx=h.Read<uintptr_t>(c+8);
        if(!h.Contains(ctx,0x59)||h.Read<uintptr_t>(ctx+0x28)!=r.map||!h.Read<uint8_t>(ctx+0x58)){
            ++contextMismatch;continue;
        }
        int id=h.Read<int32_t>(ctx+0x20);
        uint32_t ctxHandle=h.Read<uint32_t>(ctx+0x50);
        if(id<0||id>=29||!(ctxHandle&0x80000000u)||ctxHandle==0xffffffffu||
           !h.Contains(manager+0x430+size_t(id)*8,8)||h.Read<uintptr_t>(manager+0x430+size_t(id)*8)!=g){
            ++registryMismatch;continue;
        }
        // The native regional finalizer uses this controller's own HG handle.
        // A selected neighboring region must never veto the actual local region.
        if(!exactLocal&&ctxHandle!=handle){++contextMismatch;continue;}
        if(target){Done("Mapa ambíguo: aguarde a transição.");return;}
        target=&r;group=id;ctl=c;handle=ctxHandle;
    }
    if(!target){
        int nativeGroups=0,nativeSlots=0;
        for(int id=0;id<29;++id){
            auto g=h.Read<uintptr_t>(manager+0x430+size_t(id)*8);
            if(!h.Contains(g,0x18)||g<0x48||!h.Contains(g-0x48,0xe0))continue;
            auto ctx=h.Read<uintptr_t>(g-0x48+8);
            if(!h.Contains(ctx,0x59)||h.Read<int32_t>(ctx+0x20)!=id)continue;
            auto msb=h.Read<uintptr_t>(ctx+0x28);
            if(!h.Contains(msb,0x28c)||h.Read<uint32_t>(msb+0x288)!=currentMap)continue;
            ++nativeGroups;nativeSlots+=std::max(0,h.Read<int32_t>(g));
        }
        char info[410];std::snprintf(info,sizeof(info),"Capacidade não reservada para o mapa %08x | reservas=%zu correspondentes=%d contexto=%d registro=%d | grupos nativos=%d slots nativos=%d",
            currentMap,reservations.size(),matching,contextMismatch,registryMismatch,nativeGroups,nativeSlots);
        Done(std::string(info)+"\n"+ReservationForMap(currentMap)+"\n"+ReservationCounters()+
            "\nA reserva não move grupos já ativos. Saia ao menu/tela inicial e carregue a região em uma sessão offline.\n"+VariantInfo(a));return;
    }
    auto& r=*target;occupancyMap=currentMap;CountSlots();int index=r.FreeSlot();
    ReservationStatus("NPCs no mapa alvo: "+std::to_string(r.initial)+
        " | slots livres="+std::to_string(ReserveCount-r.Occupied())+" | "+r.shadowStorageStatus,currentMap);
    if(index<0){Done("Limite de 4 entidades simultâneas. Aguarde a remoção nativa de um inimigo para liberar vaga.");return;}
    int slot=r.initial+index,visible=r.initial+r.used;
    auto slotAddress=r.table+size_t(slot)*0x38;
    if(index>r.used||!CacheValid(h,r)||h.Read<int32_t>(r.group)!=visible||
       !h.Contains(r.table,size_t(r.initial+ReserveCount)*0x38)||
       h.Read<uintptr_t>(slotAddress)||h.Read<uintptr_t>(slotAddress+8)){
        Done("Grupo reservado, mas slot/cache ainda não está pronto. | "+ReservationForMap(currentMap));return;
    }
    if(!h.Contains(writer,0x38)){Done("Contexto gráfico não disponível.");return;}
    const bool enemyAlly=req.team==TeamEnemyHostile;
    EnemyAllyTeam selection;
    int nativeTeam=req.team;
    if(enemyAlly){
        selection=ResolveEnemyAlly(rt,h,manager);
        if(selection.team<0){
            Done("Hostil aos inimigos: nenhuma facção nativa verificada contra inimigos comuns e amigável ao jogador. Spawn cancelado.");return;
        }
        nativeTeam=selection.team;
    }
    if(!NpcRow(rt,h,a.npc)){Done("NpcParam não resolvido para esta variante.");return;}
    if(a.human>0){
        // Native PlayerIns factory fetches ChrInitParam before constructing a
        // profile; never enter that branch with a missing source param.
        const auto pm=Root(rt,0x2313a00);
        if(!h.Contains(pm,0xb10)||h.Read<int32_t>(pm+0x15*0x48+0x10)<=0){
            Done("ChrInitParam indisponível para a variante humana.");return;
        }
        alignas(8) std::array<uint64_t,2> humanRef{uint32_t(-1),0};
        Call(rt,0x5f4308,humanRef.data(),uint32_t(a.human));
        if(!h.Contains(humanRef[1],1,1)){Done("ChrInitParam ausente para a variante humana.");return;}
    }
    float yaw=std::atan2(2.f*(rotation[3]*rotation[1]+rotation[0]*rotation[2]),
                         1.f-2.f*(rotation[1]*rotation[1]+rotation[2]*rotation[2]));
    auto pos=position;float distance=req.cm/100.f;pos[0]+=std::sin(yaw)*distance;pos[2]+=std::cos(yaw)*distance;
    if(!std::isfinite(yaw)||!std::isfinite(pos[0])||!std::isfinite(pos[1])||!std::isfinite(pos[2])){
        Done("Pose local inválida.");return;
    }
    Append ap;std::string error;if(!Prepare(rt,h,r,a,pos,yaw,ctl,group,index,ap,error)){
        char detail[384];std::snprintf(detail,sizeof(detail),"Modelo=%s NPC=%d Think=%d origem=%08x destino=%08x categoria=%d grupo=%d slot=%d PARTS=%d MODEL=%d scripts=%d",a.model.c_str(),a.npc,a.think,a.map,currentMap,a.modelType,group,slot,r.parts,r.models,ap.oldScriptCount);
        auto result="Entity Lab: "+error+"\n"+detail;LOGW("EntityLab","%s",result.c_str());Done(result);return;
    }
    ResetCache(h,r,index);
    const bool extending=index==r.used;
    if(extending){Write(r.group,visible+1);Write(r.cache+0x10,visible+1);}
    Call<bool>(rt,0x2ec0e0,r.group,r.map,uint32_t(group),slot,1);
    auto actor=h.Read<uintptr_t>(r.table+size_t(slot)*0x38);
    if(!actor&&!h.Read<uintptr_t>(slotAddress+8)){if(extending){Write(r.group,visible);Write(r.cache+0x10,visible);}Rollback(rt,h,r,ap);Done("Construtor nativo não registrou entidade no slot novo. | "+VariantInfo(a));return;}
    // Native owns a new actor from this point. Never free its descriptor under it, even if validation fails.
    r.allocations[index]=ap.blob;if(extending)++r.used;
    if(ap.newModel)++r.addedModelCount[ap.modelType];
    if(ap.newModel||ap.replaceModel)r.modelAllocations[ap.modelIndex-r.models]=ap.modelBlob;
    Free(rt,ap.oldPart);Free(rt,ap.oldModel);
    uint32_t key=NativeKey(group,slot);
    auto& record=r.slots[index];record={};record.occupied=true;
    record.actor=actor?actor:h.Read<uintptr_t>(slotAddress+8);record.id=ap.id;record.key=key;record.group=group;record.modelIndex=ap.modelIndex;
    CountSlots();
    ReservationStatus("NPCs no mapa alvo: "+std::to_string(r.initial)+
        " | slots livres="+std::to_string(ReserveCount-r.Occupied())+" | "+r.shadowStorageStatus,currentMap);
    Write(ctl+0x78,ap.script);Write(ctl+0x70,ap.oldScriptCount+1);Free(rt,ap.oldScript);
    auto expectedVt=rt.main.Addr(a.human>0?0x1b02b20:0x1b02148);
    if(!h.Contains(actor,0x540)||h.Read<uintptr_t>(actor)!=expectedVt||h.Read<uint32_t>(actor+8)!=key||
       h.Read<uintptr_t>(actor+0x18)!=r.table+size_t(slot)*0x38||
       h.Read<uintptr_t>(actor+0x88)!=r.map||h.Read<int32_t>(actor+0x90)!=r.parts+index||
       Call<uintptr_t>(rt,0x323b58,manager,key)!=actor){
        Done("Registro nativo retornou identidade/classe inesperada. Descritor retido; recarregue o mapa.");return;
    }
    alignas(8) std::array<uint64_t,2> context{};
    Call(rt,0x2e94d8,context.data());
    Call(rt,0x2e9cc0,context.data(),actor,group,r.map,uint32_t(slot));
    Call(rt,0x2e94ec);
    const auto bind=Virtual(rt,h,actor,0x88),finish=Virtual(rt,h,actor,0x6a0);
    if(!bind||!finish){Done("Ator criado; finalizadores gráficos não verificados.");return;}
    arch::GuestCall<void>(reinterpret_cast<const void*>(bind),actor,writer,handle);
    arch::GuestCall<void>(reinterpret_cast<const void*>(finish),actor,h.Read<uintptr_t>(ctl+0xa0));
    if(enemyAlly)record.enemyTeam=nativeTeam;
    ApplyTeam(rt,h,actor,nativeTeam);
    observing=Observation{r.group,actor,r.table,r.map,manager,ctl,slot,ap.id,nativeTeam,key,Clock::now()+std::chrono::seconds(15),enemyAlly,selection.bosses};
    Status("Ator novo registrado: "+VariantInfo(a)+"\nAguardando recursos e inicialização nativos...");
    LOGI("EntityLab","new actor model=%s id=%d group=%d slot=%d key=%x",a.model.c_str(),ap.id,group,slot,key);
}
inline std::u16string MapPath(uint32_t id){
    char name[80];
    std::snprintf(name,sizeof(name),"map:/MapStudio/m%02u_%02u_%02u_%02u.msb",
        id>>24,(id>>16)&255,(id>>8)&255,id&255);
    std::u16string s;for(char* p=name;*p;++p)s.push_back(char16_t(*p));return s;
}
inline void StartScan(const Runtime& rt,const Heap& h){
    auto manager=Root(rt,0x22cf7a8);
    auto table=h.Contains(manager,0x2c)?h.Read<uintptr_t>(manager+0x10):0;
    if(!h.Contains(table,0x28)){Status("Gerenciador de mapas indisponível. Entre no mundo.");return;}
    int count=h.Read<int32_t>(table+0x18);auto entries=h.Read<uintptr_t>(table+0x20);
    if(count<=0||count>1024||!h.Contains(entries,size_t(count)*0x68)){Status("Lista nativa de mapas indisponível.");return;}
    std::set<uint32_t> seen;scanMaps.clear();
    for(int i=0;i<count;++i){
        uint32_t id=h.Read<uint32_t>(entries+size_t(i)*0x68+8);
        if((id>>24)>0&&(id>>24)<=99&&((id>>16)&255)<=99&&((id>>8)&255)<=99&&(id&255)<=99&&
           !indexedMaps.count(id)&&seen.insert(id).second)scanMaps.push_back(id);
    }
    scanIndex=scanFailed=0;scanning=true;scanNext={};Status("Indexando descritores de todos os mapas conhecidos pelo jogo...");
}
inline void ScanTick(const Runtime& rt,const Heap& h,bool safe){
    auto now=Clock::now();
    if(!access||!armed||netEnabled){if(scanResource){Call(rt,0x1b3394,scanResource);scanResource=0;}scanning=false;return;}
    if(!safe)return;
    if(scanRequested.exchange(false)&&!scanning){
        nameCursor=0;namesByNpc.clear();
        for(const auto& [g,r]:reservations)if(h.Contains(g,0x18)&&h.Read<uintptr_t>(g+8)==r.table&&h.Contains(r.map,0x3b0))CaptureMap(h,r.map);
        StartScan(rt,h);
    }
    if(!scanning||now<scanNext)return;
    if(scanResource){
        const auto map=h.Contains(scanResource,0x58)?h.Read<uintptr_t>(scanResource+0x50):0;
        bool ready=h.Contains(scanResource,0x58)&&h.Read<uint8_t>(scanResource+0x38)==4;
        if(!ready&&now-scanAt<std::chrono::seconds(8))return;
        if(ready&&h.Contains(map,0x3b0)){
            CaptureMap(h,map,scanMaps[scanIndex]);indexedMaps.insert(scanMaps[scanIndex]);
        }else ++scanFailed;
        Call(rt,0x1b3394,scanResource);scanResource=0;++scanIndex;scanNext=now+std::chrono::milliseconds(120);
    }
    if(scanIndex>=scanMaps.size()){
        scanning=false;
        std::lock_guard<std::mutex> l(uiMutex);
        if(!busy)status="Catálogo: "+std::to_string(catalog.size())+" variantes; "+
            std::to_string(indexedMaps.size())+" mapas indexados; "+std::to_string(scanFailed)+" falhas nesta varredura.";
        return;
    }
    if(now<scanNext)return;
    auto path=MapPath(scanMaps[scanIndex]);
    scanResource=Call<uintptr_t>(rt,0x1b4154,path.c_str(),uintptr_t(0));
    scanAt=now;
    if(!scanResource){++scanFailed;++scanIndex;scanNext=now+std::chrono::milliseconds(120);}
    {
        std::lock_guard<std::mutex> l(uiMutex);
        if(!busy)status="Indexando mapas "+std::to_string(scanIndex)+"/"+std::to_string(scanMaps.size())+
            " · "+std::to_string(catalog.size())+" variantes. Aguarde no jogo.";
    }
}
inline bool BatchTick(const Runtime& rt,const Heap& h,uintptr_t manager,bool safe){
    std::optional<BatchRequest> work;bool cancelled=false;
    {
        std::lock_guard<std::mutex> lock(uiMutex);
        if(!batchRequest)return false;
        cancelled=!access||!armed||netEnabled||Clock::now()-batchRequest->at>std::chrono::seconds(30);
        if(!safe&&!cancelled)return true;
        work=batchRequest;batchRequest.reset();
    }
    observing.reset();
    if(cancelled||!access||!armed||netEnabled){Done("Ação cancelada: acesso, sessão, mapa ou tempo de espera mudou.");return true;}
    ExecuteBatch(rt,h,manager,work->action);return true;
}
inline void Tick(const Runtime& rt,uintptr_t manager,uint32_t map,bool safe,uintptr_t writer,uint32_t handle,
                 const std::array<float,4>& pos,const std::array<float,4>& rot){
    if(!installed)return;
    if(!armed&&!scanning&&!observing)return;
    const Heap h;std::lock_guard<std::recursive_mutex> lock(nativeMutex);
    if(safe&&access&&armed&&!netEnabled){
        const auto local=h.Contains(manager,0x68)?h.Read<uintptr_t>(manager+0x60):0;
        const auto region=h.Contains(local,0x330)?h.Read<uintptr_t>(local+0x328):0;
        const auto localMap=h.Contains(region,0x18)?h.Read<uintptr_t>(region+0x10):0;
        if(h.Contains(localMap,0x28c)&&h.Read<uint32_t>(localMap+0x288))map=h.Read<uint32_t>(localMap+0x288);
        if(map&&occupancyMap.exchange(map)!=map)CountSlots();
        CollectRecyclable(rt,h,manager);MaintainEnemyAllies(rt,h,manager);UpdateRecycleReport(rt,h,manager);
    }
    if(BatchTick(rt,h,manager,safe))return;
    bool spawnPending=false;
    {std::lock_guard<std::mutex> l(uiMutex);spawnPending=request.has_value();}
    // Do not start/advance unrelated MSB loading in the same tick as a spawn.
    // Once an already requested resource is settled, the next tick can spawn.
    if((spawnPending||observing)&&scanResource&&access&&armed&&!netEnabled){
        if(!safe)return;
        ScanTick(rt,h,safe);
        if(scanResource)return;
    }else if(!spawnPending&&!observing)ScanTick(rt,h,safe);
    if(safe&&access&&armed&&!netEnabled&&!spawnPending&&!observing)ResolveNames(rt,h);
    // The writer is shared by the native regional bind routine (0x66d10c).
    // Recover it independently if the selected graphics block differs from the
    // player's map; Spawn still requires an exact live controller and handle.
    if(safe&&!writer){
        const auto root=Root(rt,0x2317588);
        const auto first=h.Contains(root,0x10)?h.Read<uintptr_t>(root+8):0;
        const auto second=h.Contains(first,8)?h.Read<uintptr_t>(first):0;
        const auto recovered=h.Contains(second,0x58)?h.Read<uintptr_t>(second+0x50):0;
        if(h.Contains(recovered,0x38))writer=recovered;
    }
    if(observing){if(safe||!access||netEnabled)Observe(rt,h,map);return;}
    std::optional<Request> work;Variant variant;
    {
        std::lock_guard<std::mutex> l(uiMutex);
        if(!request)return;
        if(!access||!armed||netEnabled||Clock::now()-request->at>std::chrono::seconds(30)){
            request.reset();busy=false;status="Solicitação cancelada: acesso, sessão ou mapa mudou.";lastResult=status;return;
        }
        if(!safe)return;
        if(!writer){status="Aguardando o contexto gráfico da região para executar o spawn.";return;}
        work=request;variant=catalog[work->index];request.reset();
    }
    Spawn(rt,h,manager,map,writer,handle,pos,rot,*work,variant);
}
} // namespace dsr::entity_lab
