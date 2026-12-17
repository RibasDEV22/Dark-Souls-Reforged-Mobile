// Host test for the actual Entity Lab runtime header against a simulated
// guest memory/native lifecycle. Not proof of behavior on Android/Switch.
#include "runtime/entity_lab/runtime.h"
#include <cassert>
using namespace dsr;
using namespace dsr::entity_lab;
using test_guest::Alloc;
using test_guest::Write;
using test_guest::Read;
constexpr int Group=1,Initial=2,Parts=7;
constexpr uint32_t Map=0x0a010000;
uintptr_t manager=0;
Reservation MakeReservation(){
    Reservation r;
    r.initial=Initial;r.used=ReserveCount;r.parts=Parts;r.shadow=true;r.defaultsReady=true;
    auto controller=Alloc(0xe0),context=Alloc(0x60);
    r.group=controller+0x48;r.map=Alloc(0x3b0);r.table=Alloc((Initial+ReserveCount)*0x38);
    r.cache=Alloc(0x50);r.category=Alloc((Initial+ReserveCount)*8);
    r.partHeader=Alloc(ShadowHeaderBytes(Parts));r.modelHeader=Alloc(0x28);
    Write(controller+8,context);Write(context+0x20,int32_t(Group));Write(context+0x28,r.map);Write(context+0x58,uint8_t(1));
    Write(r.group,int32_t(Initial+ReserveCount));Write(r.group+8,r.table);
    Write(r.map+0x48,r.partHeader);Write(r.map+0x30,r.modelHeader);Write(r.map+0x1f0,r.category);
    Write(r.map+0x1e8,int32_t(Initial+ReserveCount));Write(r.map+0x288,Map);
    Write(r.cache+8,r.group);Write(r.cache+0x10,int32_t(Initial+ReserveCount));
    for(size_t i=0;i<CacheStride.size();++i)Write(r.cache+0x18+i*8,Alloc((Initial+ReserveCount)*CacheStride[i]));
    Write(r.partHeader+0x10,int32_t(Parts+ReserveCount+1));
    Write(manager+0x430+Group*8,r.group);Write(manager+0x170,int32_t(1));Write(manager+0x178,r.group);
    auto caches=Alloc(0x30);Write(manager+0x518,caches);Write(caches+8,int32_t(4));Write(caches+0x10+Group*8,r.cache);
    auto script=Alloc((Initial+ReserveCount)*8);Write(controller+0x78,script);Write(controller+0x70,int32_t(Initial));
    for(int i=0;i<Initial;++i){Write(script+i*8,int32_t(100+i));Write(script+i*8+4,NativeKey(Group,i));}
    auto native=Alloc(0x540);Write(r.table,native);Write(r.table+0x10,int32_t(2));Write(r.table+0x14,int32_t(2));
    return r;
}
void Populate(Reservation& r,int i,int id){
    assert(r.FreeSlot()==i);
    auto slot=r.table+size_t(Initial+i)*0x38;
    auto actor=Alloc(0x540),part=r.allocations[i]?r.allocations[i]:Alloc(sizeof(Blob));
    auto controller=r.group-0x48,script=Read<uintptr_t>(controller+0x78);
    auto count=Read<int32_t>(controller+0x70);
    r.allocations[i]=part;
    Write(r.category+size_t(Initial+i)*8,part);Write(r.partHeader+0x18+size_t(Parts+i)*8,part);
    Write(part+offsetof(Blob,common),int32_t(id));
    Write(script+count*8,int32_t(id));Write(script+count*8+4,NativeKey(Group,Initial+i));Write(controller+0x70,count+1);
    Write(slot,actor);Write(slot+0x10,int32_t(2));Write(slot+0x14,int32_t(2));
    Write(actor,GetRuntime().main.Addr(0x1b02148));Write(actor+8,NativeKey(Group,Initial+i));
    Write(actor+0x18,slot);Write(actor+0x88,r.map);Write(actor+0x90,int32_t(Parts+i));
    Write(actor+0xb4,uint32_t(CompactKey(Group,Initial+i)));
    Write(actor+0x388,int32_t(100));Write(actor+0x38c,int32_t(100));
    auto& x=r.slots[i];x={};x.actor=actor;x.id=id;x.group=Group;x.key=NativeKey(Group,Initial+i);x.occupied=true;x.seenAlive=true;
}
int main(){
    auto& rt=GetRuntime();Heap h;manager=Alloc(0x548);
    Write(rt.main.Addr(0x22cf620),manager);
    // Configuration deliberately lives outside the guest heap (read-only segment).
    auto config=rt.main.Addr(0x1c00000);
    Write(manager+8,config);Write(config+0x18,int32_t(3));
    Write(rt.main.Addr(0x22cf670),Alloc(0xf8));Write(rt.main.Addr(0x22cadc8),Alloc(0x38));
    auto r=MakeReservation();auto group=r.group;
    auto& live=reservations.emplace(group,std::move(r)).first->second;
    auto native=Read<uintptr_t>(live.table);
    access=armed=recycleHook=true;occupancyMap=Map;
    assert(LiveOwner(rt,h,manager,live,Group));
    // Fill all four slots, simulate another native reset during a clear,
    // then prove the same physical indices host new IDs over multiple cycles.
    for(int cycle=0;cycle<5;++cycle){
        for(int i=0;i<ReserveCount;++i)Populate(live,i,1000+cycle*ReserveCount+i);
        CountSlots();assert(live.FreeSlot()==-1&&localActiveCount==4);
        Write(manager+0x544,int32_t(3));
        ExecuteBatch(rt,h,manager,BatchAction::Clear);
        assert(retiringCount==4&&live.Occupied()==4);
        LifecyclePass(0.016,manager);assert(live.Occupied()==4);
        Write(manager+0x544,int32_t(0));
        // Replace an actor pointer while retaining exact verified descriptor/key.
        auto slot=live.table+size_t(Initial)*0x38;
        auto old=live.slots[0].actor,updated=Alloc(0x540);
        std::memcpy(reinterpret_cast<void*>(updated),reinterpret_cast<void*>(old),0x540);Write(slot,updated);
        LifecyclePass(0.016,manager);assert(live.slots[0].actor==updated&&live.Occupied()==4);
        LifecyclePass(0.016,manager);
        // No general tick: the state-0 window must release within native pass.
        assert(live.Occupied()==0&&live.FreeSlot()==0&&localActiveCount==0);
        assert(Read<int32_t>(group-0x48+0x70)==Initial);
        assert(Read<uintptr_t>(live.table)==native&&Read<int32_t>(live.table+0x10)==2);
        for(int i=0;i<ReserveCount;++i)assert(Read<int32_t>(live.allocations[i]+offsetof(Blob,common))==-1);
    }
    assert(releasedCount==20&&test_guest::destroyed==20);
    // Natural death releases just one slot; a second live actor stays intact.
    Populate(live,0,2000);Populate(live,1,2001);CountSlots();
    auto first=live.slots[0].actor,second=live.slots[1].actor;
    Write(first+0x388,int32_t(0));live.slots[0].deathAt=Clock::now()-std::chrono::seconds(7);
    CollectRecyclable(rt,h,manager);assert(retiringCount==1);
    LifecyclePass(0.016,manager);LifecyclePass(0.016,manager);
    assert(live.FreeSlot()==0&&live.Occupied()==1&&live.slots[1].actor==second);
    // A backup must never be mistaken for a free slot.
    auto secondSlot=live.table+size_t(Initial+1)*0x38;
    Write(secondSlot,uintptr_t(0));Write(secondSlot+8,second);
    ExecuteBatch(rt,h,manager,BatchAction::Clear);
    LifecyclePass(0.016,manager);
    assert(live.Occupied()==1&&live.slots[1].manualRelease);
}
