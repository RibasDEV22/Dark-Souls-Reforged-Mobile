#include "runtime/ground_items/ground_item_sync.h"
#include "runtime/mimic_runtime_access.h"
#include "runtime/ground_items/native_item_resolver.h"
#include "common/log.h"
#include <atomic>
#include <mutex>
#include <algorithm>
#include <deque>
#include <array>
namespace dsr::ground_items {
namespace {
using namespace player_mimic::runtime_access;
constexpr uint64_t kPickup=0x339d08,kInsert=0x339910;
std::atomic<bool> installed{false};
thread_local bool localPickup=false;
std::mutex noticesMu;
std::deque<std::array<int32_t,3>> notices;
std::string nativeMenuTextureNames;
unsigned iconLogCount=0;
void NotifyPickup(uint32_t id,uint32_t quantity){
    if(!quantity||quantity>1000000)return;
    // Resolve on the native pickup thread, not from the Android UI thread.
    const auto& runtime=GetRuntime();
    const auto icon=ResolveNativeItemIcon(runtime,id);
    std::lock_guard lock(noticesMu);
    if(nativeMenuTextureNames.empty()){
        nativeMenuTextureNames=ReadNativeMenuTextureNames(runtime);
        if(!nativeMenuTextureNames.empty())LOGI("ItemResolver","Native menu TPF names: %s",nativeMenuTextureNames.c_str());
    }
    if(iconLogCount<128){++iconLogCount;LOGI("ItemResolver","Native item=%08x iconId=%d",id,icon);}
    if(notices.size()>=128)notices.pop_front();
    notices.push_back({static_cast<int32_t>(id),static_cast<int32_t>(quantity),icon});
}
uintptr_t Root(const Runtime& rt,uint64_t off){
    if(off>rt.main.size()||rt.main.size()-off<8)return 0;
    uintptr_t p=0;std::memcpy(&p,reinterpret_cast<const void*>(rt.main.Addr(off)),8);return p;
}
int32_t InventoryCount(const Runtime& rt,const Heap& heap,uint32_t category,uint32_t id){
    auto manager=Root(rt,0x22cadc8);
    if(!heap.Contains(manager,0x18))return -1;
    auto data=heap.Read<uintptr_t>(manager+0x10);
    if(!heap.Contains(data,0x410))return -1;
    return Call<int32_t>(rt,0x252e34,data+0x260,category,id);
}

uint32_t InsertHook(uint32_t category,uint32_t id,uint32_t quantity,int32_t property){
    const auto& rt=GetRuntime();Heap heap;
    const auto before=localPickup&&category==0x40000000u?InventoryCount(rt,heap,category,id):-1;
    const auto result=Call<uint32_t>(rt,kInsert,category,id,quantity,property);
    if(localPickup&&result==0&&quantity){
        const auto cat=category>>28;
        if(cat==0||cat==1||cat==2)NotifyPickup(category|id,quantity);
        else if(cat==4&&before>=0){
            const auto after=InventoryCount(rt,heap,category,id);
            if(after>before)NotifyPickup(category|id,std::min(quantity,uint32_t(after-before)));
        }
    }
    return result;
}
void PickupHook(uintptr_t manager,uint32_t handle){
    const bool previous=localPickup;
    localPickup=installed.load();
    Call(GetRuntime(),kPickup,manager,handle);
    localPickup=previous;
}
bool Hook(Runtime& rt,uint64_t at,uint64_t target,const void* fn){
    const uint32_t expected=0x94000000u|(uint32_t((int64_t(target)-int64_t(at))/4)&0x03ffffffu);
    std::string why;bool ok=rt.main.HookCall(at,expected,fn,&why);
    LOGI("GroundItems","hook %llx %d %s",(unsigned long long)at,int(ok),why.c_str());return ok;
}
}

void Install(Runtime& rt){
    if(rt.main_nso.build_id_hex!=player_reader::kSwitch100BuildId||rt.config.dry_run||!arch::CanExecuteGuest())return;
    bool ok=true;
    for(auto at:{0x114764u,0x1147e4u,0x114864u,0x1149b8u})ok=Hook(rt,at,kPickup,reinterpret_cast<const void*>(&PickupHook))&&ok;
    ok=Hook(rt,0x339e90,kInsert,reinterpret_cast<const void*>(&InsertHook))&&ok;
    installed=ok;
}
void Session(int32_t){}
bool NeedsTick(){return false;}
void Tick(const Runtime&,uintptr_t,bool){}
std::vector<int32_t> Poll(int32_t){return {};}
bool Submit(int32_t,const int32_t*,size_t){return false;}
int GrantInvasionGood(const Runtime&,uint32_t,int){return 0;}
std::vector<int32_t> PollPickupNotices(){
    std::lock_guard lock(noticesMu);std::vector<int32_t> out;
    out.reserve(notices.size()*3);
    for(const auto& event:notices)out.insert(out.end(),event.begin(),event.end());
    notices.clear();return out;
}
std::string MenuTextureNames(){
    std::lock_guard lock(noticesMu);return nativeMenuTextureNames;
}

std::string Status(){return "Local pickup notices only";}
}
