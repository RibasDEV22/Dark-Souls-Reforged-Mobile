#pragma once
#include "runtime/mimic_animation/pair_clip_policy.h"
#include "runtime/mimic_animation/native_pair_observer.h"
#include "runtime/mimic_animation/animation_native.h"
#include <mutex>
namespace dsr::player_mimic::animation::pair_clip {
using namespace runtime_access;
// Independent read-only ThrowParam lookup. Match both the sorted index and
// the row ID. All bytes must be inside the currently loaded guest heap.
// Do not call the native lookup's default-row fallback or pair initializer.
struct ThrowTableView {uintptr_t root=0,container=0,table=0,sorted=0;uint16_t count=0;int32_t raw=0;};
inline ThrowTableView ReadThrowTable(const Runtime& rt,const Heap& heap){
    if(rt.main_nso.build_id_hex!=player_reader::kSwitch100BuildId)return {};
    const auto addr=rt.main.Addr(0x2314c08);
    if(!InRange(rt.main.base(),rt.main.size(),addr,sizeof(uintptr_t)))return {};
    uintptr_t root=0;std::memcpy(&root,reinterpret_cast<const void*>(addr),sizeof(root));
    if(!heap.Contains(root,0x10))return {};
    const auto container=heap.Read<uintptr_t>(root+8);
    if(!heap.Contains(container,0x40))return {};
    const auto table=heap.Read<uintptr_t>(container+0x38);
    if(table<0x10||!heap.Contains(table-0x10,0x50,4))return {};
    const auto count=heap.Read<uint16_t>(table+0xa);
    const auto raw=heap.Read<int32_t>(table-0x10);
    if(!count||raw<0||raw>0x4000000)return {};
    const auto sorted=table+((uint32_t(raw)+15u)&~15u);
    if(!heap.Contains(sorted,size_t(count)*8,4)||
       !heap.Contains(table+0x30,size_t(count)*12,4))return {};
    return {root,container,table,sorted,count,raw};
}
inline bool SameThrowTable(const Runtime& rt,const Heap& heap,const ThrowTableView& v){
    const auto addr=rt.main.Addr(0x2314c08);
    if(!v.table||!InRange(rt.main.base(),rt.main.size(),addr,sizeof(uintptr_t)))return false;
    uintptr_t root=0;std::memcpy(&root,reinterpret_cast<const void*>(addr),sizeof(root));
    return root==v.root&&heap.Read<uintptr_t>(v.root+8)==v.container&&heap.Read<uintptr_t>(v.container+0x38)==v.table&&
           heap.Read<uint16_t>(v.table+0xa)==v.count&&heap.Read<int32_t>(v.table-0x10)==v.raw;
}
inline ClipPlan ReadPlan(const Runtime& rt,const Heap& heap,int32_t param,uintptr_t expectedRow=0){
    if(param<0)return {};
    const auto view=ReadThrowTable(rt,heap);
    if(!view.table)return {};
    const auto table=view.table,sorted=view.sorted;
    const auto count=view.count;
    unsigned lo=0,hi=count;
    while(lo<hi){
        const unsigned mid=lo+(hi-lo)/2;
        const auto entry=sorted+size_t(mid)*8;
        const auto id=heap.Read<uint32_t>(entry);
        if(id<uint32_t(param)){lo=mid+1;continue;}
        if(id>uint32_t(param)){hi=mid;continue;}
        const int idx=heap.Read<int32_t>(entry+4);
        if(idx<0||idx>=count)return {};
        const auto record=table+0x30+size_t(idx)*12;
        if(heap.Read<uint32_t>(record)!=uint32_t(param))return {};
        const auto offset=heap.Read<uint32_t>(record+4);
        if(offset>0x4000000||offset<0x30||!heap.Contains(table+offset,0x3c,4))return {};
        const auto row=table+offset;
        if(expectedRow&&row!=expectedRow)return {};
        ClipPlan plan{heap.Read<int32_t>(row+0x24),heap.Read<int32_t>(row+0x28)};
        if(!SameThrowTable(rt,heap,view)||
           heap.Read<uint32_t>(entry)!=uint32_t(param)||heap.Read<int32_t>(entry+4)!=idx||
           heap.Read<uint32_t>(record)!=uint32_t(param)||heap.Read<uint32_t>(record+4)!=offset)return {};
        return plan.Valid()?plan:ClipPlan{};
    }
    return {};
}
struct SourceClip {int id=-1,slot=-1,token=-1,elapsed=-1;};
inline SourceClip Source(const NetState& state,ClipPlan plan){
    for(int layer=0;layer<2;++layer){
        const int iw=layer?111:108,base=layer?118:113;
        if(SourceFrame(plan,state[iw],state[iw+1],state[base],state[base+1],
                       state[base+3],state[base+4]))return {state[iw],state[iw+1],state[base+4],state[base]};
    }
    return {};
}
inline int SourceToken(const NetState& state,ClipPlan plan){return Source(state,plan).token;}
inline bool HasSpecialSource(const NetState& state){
    for(int l=0;l<2;++l){
        const int iw=l?111:108,base=l?118:113,id=state[iw];
        if(SourceFrame({id,id},id,state[iw+1],state[base],state[base+1],state[base+3],state[base+4]))return true;
    }
    return false;
}
// Value-only result, never retained pointers into the ThrowParam table.
// A damage receipt cannot invent a pair type: the local table and source
// timeline must agree on a single visual reaction/phase. Equivalent rows
// are allowed because the exact requested output clip is unchanged.
struct ReactionVisual {int param=-1,phase=-1;ClipPlan base{},plan{};SourceClip source{};};
inline ReactionVisual FindReactionVisual(const Runtime& rt,const Heap& heap,const NetState& state,int reaction,int slot){
    if(!SpecialSlot(slot)||!hybrid_animation::CriticalClip(reaction)||!HasSpecialSource(state))return {};
    const auto view=ReadThrowTable(rt,heap);
    if(!view.table||view.count>4096)return {}; // bounded per damage receipt, never per idle frame
    ReactionVisual result{};
    for(unsigned idx=0;idx<view.count;++idx){
        const auto record=view.table+0x30+size_t(idx)*12;
        const auto id=heap.Read<uint32_t>(record),offset=heap.Read<uint32_t>(record+4);
        if(id>0x7fffffffu||offset<0x30||offset>0x4000000||!heap.Contains(view.table+offset,0x3c,4))continue;
        const auto row=view.table+offset;
        const int recipient=heap.Read<int32_t>(row+0x28);
        if(recipient!=reaction&&(recipient<0||recipient>0xffffff-3||recipient+3!=reaction))continue;
        const auto base=ReadPlan(rt,heap,int32_t(id),row); // verify sorted ID and exact row
        if(!base.Valid()||base.recipient!=recipient)continue;
        for(int phase=0;phase<2;++phase){
            const auto plan=PhasePlan(base,phase);
            if(!plan.Valid()||plan.recipient!=reaction)continue;
            const auto source=Source(state,plan);
            if(source.token<0)continue;
            if(result.param>=0&&(result.source.id!=source.id||result.source.token!=source.token||
               result.source.slot!=source.slot||result.phase!=phase))return {}; // ambiguous, fail closed
            if(result.param<0)result={int32_t(id),phase,base,plan,source};
        }
    }
    if(result.param<0||!SameThrowTable(rt,heap,view))return {};
    const auto checked=ReadPlan(rt,heap,result.param);
    if(checked.initiator!=result.base.initiator||checked.recipient!=result.base.recipient)return {};
    return result;
}
inline Timeline ExactTrack(const Heap& heap,uintptr_t actor,int id,int slot){
    if(id<0||!SpecialSlot(slot))return {};
    const auto component=Component(heap,actor),slots=Slots(heap,component);
    if(!slots||heap.Read<uint8_t>(slots+size_t(slot)*0xa8+0xa1))return {};
    const auto t=ReadTimeline(heap,component,slot);
    if(t.id!=id||t.token<0||t.loop||t.state<1||t.state>=3||
       !(std::isfinite(t.time)&&std::isfinite(t.duration)&&t.duration>0.f&&t.duration<=120.f&&
         t.time>=0.f&&t.time<t.duration-.035f))return {};
    return t;
}
// Track identity, not the original slot number, defines a live occurrence.
inline Timeline ExactTrackForToken(const Heap& heap,uintptr_t actor,int id,int& slot,int token){
    if(!SpecialSlot(slot))return {};
    const auto preferred=ExactTrack(heap,actor,id,slot);
    if(preferred.token>=0&&(token<0||preferred.token==token))return preferred;
    const int alternate=slot==28?12:28;
    const auto other=ExactTrack(heap,actor,id,alternate);
    if(other.token>=0&&(token<0||other.token==token)){slot=alternate;return other;}
    return {};
}
struct PhaseTrack {Timeline track{};int phase=-1;};
inline PhaseTrack CapturePairedTrack(const Heap& heap,uintptr_t actor,ClipPlan base,unsigned state,int preferred){
    const auto component=Component(heap,actor),slots=Slots(heap,component);
    if(!slots||!base.Valid())return {};
    PhaseTrack selected{};
    for(int slot:{SpecialSlot(preferred)?preferred:28,preferred==12?28:12}){
        if(!SpecialSlot(slot))continue;
        const auto record=slots+size_t(slot)*0xa8;
        const auto t=ReadTimeline(heap,component,slot);
        if(t.token<0||!PairCaptureCandidate(base,state,heap.Read<int32_t>(record),t.id,slot,t.loop,
            heap.Read<uint8_t>(record+0xa1)!=0,t.state,t.time,t.duration))continue;
        const int phase=ActualPhase(base,state,t.id);
        if(phase>selected.phase)selected={t,phase};
        if(phase==1)break; // continuation cannot be replaced by stale entry
    }
    return selected;
}
inline Timeline CaptureEntry(const Runtime& rt,const Heap& heap,uintptr_t local,int preferred){
    if(rt.main_nso.build_id_hex!=player_reader::kSwitch100BuildId)return {};
    const auto node=native_pair::ReadNode(heap,local);
    if(!node.address||node.state<1||node.state>4||node.param>0x7fffffffu)return {};
    const auto live=ReadLivePlayerTable(rt,heap);
    if(!live||live.local!=local)return {};
    bool paired=false;
    for(size_t entry=1;entry<6;++entry){
        const auto actor=heap.Read<uintptr_t>(live.entries+entry*0x38);
        if(native_pair::Read(rt,heap,local,actor)){paired=true;break;}
    }
    if(!paired&&!native_pair::ReadEntity(rt,heap,local))return {};
    const auto plan=ReadPlan(rt,heap,int32_t(node.param),node.parameter);
    if(!plan.Valid())return {};
    return CapturePairedTrack(heap,local,plan,node.state,preferred).track;
}
// Both native phases play two recipient slots. Do not replace existing
// or pending one-shots. Completed slots can retain the same ID from an
// earlier occurrence; the per-interaction repair ledger prevents replay.
struct EntrySlots {bool pending=false,occupied=false,matching=false,active=false;};
inline EntrySlots InspectEntrySlots(const Heap& heap,uintptr_t component,int id){
    EntrySlots out;
    const auto slots=Slots(heap,component);
    if(!slots){out.occupied=true;return out;}
    for(int slot:{28,12}){
        const auto record=slots+size_t(slot)*0xa8;
        const bool pending=heap.Read<uint8_t>(record+0xa1)!=0;
        out.pending|=pending;
        const auto t=ReadTimeline(heap,component,slot);
        const bool activeState=t.id>=0&&!t.loop&&t.state>=1&&t.state<3;
        const bool clockValid=std::isfinite(t.time)&&std::isfinite(t.duration)&&t.time>=0.f&&t.duration>0.f;
        const bool playing=activeState&&clockValid&&t.time<t.duration-.035f;
        out.matching|=(pending&&heap.Read<int32_t>(record)==id)||(playing&&t.id==id);
        out.active|=playing&&t.id==id&&t.token>=0;
        out.occupied|=activeState&&(!clockValid||playing);
    }
    return out;
}
enum class PlayResult { PreflightRejected, Rejected, Partial, Submitted };
template<class Permit>
inline PlayResult DispatchRecipient(const Runtime& rt,const Heap& heap,uintptr_t actor,int id,uintptr_t component,Permit permit){
    // Ghidra 02de528 is the native actor-level paired clip dispatcher.
    // Unlike two bare component requests it records the special handles
    // and current action state. Do not create a ThrowNode or replay damage.
    if(rt.main_nso.build_id_hex!=player_reader::kSwitch100BuildId||id<0||id>0xffffff||
       !heap.Contains(actor,0x3f0)||!heap.Contains(component,0x48)||Component(heap,actor)!=component)return PlayResult::PreflightRejected;
    const auto action=heap.Read<uintptr_t>(actor+0x20);
    const auto context=heap.Read<uintptr_t>(component+0x40);
    const auto node=heap.Read<uintptr_t>(actor+0x3e8);
    const auto managerAddress=rt.main.Addr(0x22cf200);
    if(!InRange(rt.main.base(),rt.main.size(),managerAddress,8)||
       !TextTarget(rt,rt.main.Addr(0x2de528))||!heap.Contains(actor,0x3f0)||
       !heap.Contains(action,4,4)||!heap.Contains(node,0xb0)||heap.Read<uintptr_t>(node+8)!=actor||
       (context&&!heap.Contains(context,0x80)))return PlayResult::PreflightRejected;
    uintptr_t manager=0;std::memcpy(&manager,reinterpret_cast<const void*>(managerAddress),8);
    if(!heap.Contains(manager,0x98)||!permit())return PlayResult::PreflightRejected;
    uintptr_t currentManager=0;
    std::memcpy(&currentManager,reinterpret_cast<const void*>(managerAddress),8);
    if(currentManager!=manager||Component(heap,actor)!=component||
       heap.Read<uintptr_t>(actor+0x20)!=action||heap.Read<uintptr_t>(actor+0x3e8)!=node||
       heap.Read<uintptr_t>(node+8)!=actor||heap.Read<uintptr_t>(component+0x40)!=context)
        return PlayResult::PreflightRejected;
    // An independent presentation may be overridden by the native state
    // machine; the watcher must still observe both real tracks.
    const auto result=Call<uint64_t>(rt,0x2de528,actor,id);
    if(!(result&1))return PlayResult::Rejected;
    if(Component(heap,actor)!=component)return PlayResult::Partial;
    // These two handles are only four-byte aligned.
    const auto a=heap.Read<std::array<uint32_t,2>>(actor+0x14c);
    const auto b=heap.Read<std::array<uint32_t,2>>(actor+0x154);
    const bool first=int32_t(a[0])==id&&a[1]==28;
    const bool second=int32_t(b[0])==id&&b[1]==12;
    return first&&second?PlayResult::Submitted:PlayResult::Partial;
}
inline PlayResult DispatchRecipient(const Runtime& rt,const Heap& heap,uintptr_t actor,int id,uintptr_t component){
    return DispatchRecipient(rt,heap,actor,id,component,[](){return true;});
}
// Repair the missing recipient clip only after reciprocal native ownership
// and an independent initiator timeline have been established.
template<class ReadPair,class Isolated>
inline unsigned RestorePairedEntry(const Runtime& rt,const Heap& heap,uintptr_t local,uintptr_t remote,
                                    int param,int id,uintptr_t dc,uintptr_t ds,bool localRecipient,
                                    ReadPair readPair,Isolated isolated){
    const auto recipient=localRecipient?local:remote;
    const auto initiator=localRecipient?remote:local;
    const auto originalSource=native_pair::ReadNode(heap,initiator);
    const auto originalRecipient=native_pair::ReadNode(heap,recipient);
    if(!originalSource.address||!originalRecipient.address||originalSource.param!=uint32_t(param)||
       originalSource.parameter!=originalRecipient.parameter)return 0;
    const auto base=ReadPlan(rt,heap,param,originalSource.parameter);
    const auto continuation=PhasePlan(base,1);
    const int phase=base.Valid()&&base.recipient==id?0:continuation.Valid()&&continuation.recipient==id?1:-1;
    if(phase<0)return 0;
    const auto plan=PhasePlan(base,phase);
    const auto verified=[&](){
        const auto pair=readPair();
        const auto sourceNode=native_pair::ReadNode(heap,initiator),recipientNode=native_pair::ReadNode(heap,recipient);
        return pair&&pair.param==uint32_t(param)&&
            sourceNode.address==originalSource.address&&sourceNode.parameter==originalSource.parameter&&
            sourceNode.actorHandle==originalSource.actorHandle&&sourceNode.partner==originalSource.partner&&
            recipientNode.address==originalRecipient.address&&recipientNode.parameter==originalRecipient.parameter&&
            recipientNode.actorHandle==originalRecipient.actorHandle&&recipientNode.partner==originalRecipient.partner&&
            (localRecipient?ActiveFromRecipient(pair.Evidence()):ActiveFromInitiator(pair.Evidence()))&&
            PhaseAllowed(localRecipient?pair.localState:pair.remoteState,phase)&&
            isolated()&&Component(heap,recipient)==dc&&Slots(heap,dc)==ds&&
            heap.Read<int32_t>(remote+0x388)>0&&heap.Read<int32_t>(local+0x388)>0;
    };
    if(!verified())return 0;
    const auto sc=Component(heap,initiator),pool=heap.Read<uintptr_t>(dc+0x10);
    if(!heap.Contains(pool,0x74)||pool==heap.Read<uintptr_t>(sc+0x10)||
       !heap.Contains(heap.Read<uintptr_t>(pool+0x10),0x10)||
       !TextTarget(rt,rt.main.Addr(kComponentPlay))||!TextTarget(rt,rt.main.Addr(kAnimationKeyValid)))return 0;
    const auto vt=heap.Read<uintptr_t>(dc);
    if(!InRange(rt.main.base(),rt.main.size(),vt,0x48))return 0;
    uintptr_t wrapper=0;std::memcpy(&wrapper,reinterpret_cast<const void*>(vt+0x40),8);
    if(wrapper!=rt.main.Addr(kComponentPlay)||!(Call<int>(rt,kAnimationKeyValid,pool,id)&1))return 0;
    const auto slots=InspectEntrySlots(heap,dc,id);
    if(slots.pending||slots.occupied||slots.matching||!verified())return 0;
    const auto currentBase=ReadPlan(rt,heap,param,originalSource.parameter),currentPlan=PhasePlan(currentBase,phase);
    if(!currentPlan.Valid()||currentPlan.recipient!=id||currentPlan.initiator!=plan.initiator)return 0;
    // Select the real active initiator phase, not only the node state:
    // the entry clip may be retiring while continuation is queued.
    const auto currentPair=readPair();
    if(!currentPair||currentPair.param!=uint32_t(param))return 0;
    const auto live=CapturePairedTrack(heap,initiator,currentBase,
        localRecipient?currentPair.remoteState:currentPair.localState,28);
    if(live.phase!=phase||live.track.token<0||live.track.time>.70f||!verified())return 0;
    const auto finalSlots=InspectEntrySlots(heap,dc,id);
    if(finalSlots.pending||finalSlots.occupied||finalSlots.matching)return 0;
    const auto result=DispatchRecipient(rt,heap,recipient,id,dc,[&]{
        if(!verified()||heap.Read<uintptr_t>(dc+0x10)!=pool||Component(heap,initiator)!=sc)return false;
        const auto pair=readPair();
        const auto currentBase=ReadPlan(rt,heap,param,originalSource.parameter);
        const auto currentPlan=PhasePlan(currentBase,phase);
        auto sourceSlot=live.track.slot;
        const auto track=ExactTrackForToken(heap,initiator,live.track.id,sourceSlot,live.track.token);
        const auto entry=InspectEntrySlots(heap,dc,id);
        return pair&&pair.param==uint32_t(param)&&currentPlan.Valid()&&currentPlan.initiator==plan.initiator&&
            currentPlan.recipient==id&&track.token==live.track.token&&track.time<=.70f&&
            ActualPhase(currentBase,localRecipient?pair.remoteState:pair.localState,track.id)==phase&&
            !entry.pending&&!entry.occupied&&!entry.matching;
    });
    return result==PlayResult::Submitted?2u:result==PlayResult::Partial?1u:0u;
}
inline unsigned RestoreReplicaEntry(const Runtime& rt,const Heap& heap,uintptr_t local,uintptr_t remote,
                                    int param,int id,uintptr_t dc,uintptr_t ds,bool localRecipient=false){
    return RestorePairedEntry(rt,heap,local,remote,param,id,dc,ds,localRecipient,
        [&]{return native_pair::Read(rt,heap,local,remote);},
        [&]{return IsolatedAnimation(rt,heap,local,remote);});
}
// Native pair is already established; no synthetic ThrowNode, HP write or
// position change. Both online and offline can recover the local recipient.
inline std::atomic<unsigned> localPairFrames{0},localPairMissing{0},localPairSubmitted{0},localPairObserved{0},localPairNoNodes{0};
inline std::atomic<int> localPairLastClip{-1};
inline std::string LocalPairStatus(){return "\nLocal pair · frames "+std::to_string(localPairFrames.load())+" · missing "+std::to_string(localPairMissing.load())+" · submitted "+std::to_string(localPairSubmitted.load())+" · observed "+std::to_string(localPairObserved.load())+" · critical without pair "+std::to_string(localPairNoNodes.load())+" · last clip "+std::to_string(localPairLastClip.load());}
template<class ReadPair,class Isolated>
inline void RepairRecipient(const Runtime& rt,const Heap& heap,uintptr_t local,
                                 uintptr_t peer,VisualRepair& repair,int64_t now,int& lastUnpairedToken,
                                 ReadPair readPair,Isolated isolated){
    const auto pair=readPair();
    if(!pair||!ActiveFromRecipient(pair.Evidence())||pair.param>0x7fffffffu){
        repair={};
        if(!pair){
            const auto t=ReadActiveCritical(heap,peer);
            if(t.Valid()&&t.token!=lastUnpairedToken){
                lastUnpairedToken=t.token;++localPairNoNodes;localPairLastClip=t.id;
                const auto a=native_pair::ReadNode(heap,local),b=native_pair::ReadNode(heap,peer);
                LOGI("NativePair","critical without reciprocal nodes id=%d slot=%d localState=%u peerState=%u",t.id,t.slot,unsigned(a.state),unsigned(b.state));
            }else if(!t.Valid())lastUnpairedToken=-1;
        }
        return;
    }
    ++localPairFrames;lastUnpairedToken=-1;
    const auto sourceNode=native_pair::ReadNode(heap,peer);
    if(!sourceNode.address||sourceNode.param!=pair.param)return;
    const auto base=ReadPlan(rt,heap,int32_t(pair.param),sourceNode.parameter);
    if(!base.Valid())return;
    const auto dc=Component(heap,local),ds=Slots(heap,dc);
    if(!ds)return;
    const auto source=CapturePairedTrack(heap,peer,base,pair.remoteState,28);
    if(source.phase<0||source.track.token<0)return;
    const auto plan=PhasePlan(base,source.phase);
    if(!plan.Valid()||!repair.ObservePhase(int32_t(pair.param),source.phase,now))return;
    const auto slots=InspectEntrySlots(heap,dc,plan.recipient);
    if(slots.active){if(repair.MarkObserved())++localPairObserved;return;}
    if(!repair.Ready(now,source.track.time,slots.pending,slots.occupied,slots.matching))return;
    const auto current=readPair();
    if(!current||current.param!=pair.param||!ActiveFromRecipient(current.Evidence())||
       !PhaseAllowed(current.localState,source.phase))return;
    repair.attempted=true;++localPairMissing;localPairLastClip=plan.recipient;
    repair.submitted=RestorePairedEntry(rt,heap,local,peer,int32_t(pair.param),
        plan.recipient,dc,ds,true,readPair,isolated)>0;
    if(repair.submitted)++localPairSubmitted;
    LOGI("NativePair","local recipient repair param=%u phase=%d id=%d accepted=%d",
         pair.param,source.phase,plan.recipient,int(repair.submitted));

}
inline void RepairLocalRecipient(const Runtime& rt,const Heap& heap,uintptr_t local,
                                 uintptr_t peer,VisualRepair& repair,int64_t now,int& lastUnpairedToken){
    RepairRecipient(rt,heap,local,peer,repair,now,lastUnpairedToken,
        [&]{return native_pair::Read(rt,heap,local,peer);},
        [&]{return IsolatedAnimation(rt,heap,local,peer);});
}
// Shared reciprocal repair in either direction. NPCs remain NPCs.
inline void RepairEntityTarget(const Runtime& rt,const Heap& heap,uintptr_t player,uintptr_t entity,
                               VisualRepair& repair,int64_t now,int& lastUnpairedToken){
    RepairRecipient(rt,heap,entity,player,repair,now,lastUnpairedToken,
        [&]{
            const auto current=native_pair::ReadEntity(rt,heap,player);
            if(current.actor!=entity)return native_pair::Observation{};
            return native_pair::Observation{current.pair.param,current.pair.remoteState,current.pair.localState};
        },
        [&]{return IsolatedAnimationGraphs(heap,entity,player);});
}
// Entity is an observed native initiator, never a synthesized player.
inline void RepairEntityRecipient(const Runtime& rt,const Heap& heap,uintptr_t player,uintptr_t entity,
                                  VisualRepair& repair,int64_t now,int& lastUnpairedToken){
    if(!entity){repair={};lastUnpairedToken=-1;return;}
    RepairRecipient(rt,heap,player,entity,repair,now,lastUnpairedToken,
        [&]{
            const auto current=native_pair::ReadEntity(rt,heap,player);
            return current.actor==entity?current.pair:native_pair::Observation{};
        },
        [&]{return IsolatedAnimationGraphs(heap,player,entity);});
}
inline bool LocalNodeIdle(const Heap& heap,uintptr_t actor){
    if(!heap.Contains(actor,0x3f0))return false;
    const auto node=heap.Read<uintptr_t>(actor+0x3e8);
    return heap.Contains(node,0xb0)&&heap.Read<uintptr_t>(node+8)==actor&&
           heap.Read<uint8_t>(node+0x20)==0;
}
struct LocalGraph {uintptr_t component=0,slots=0,pool=0;};
inline LocalGraph ReadyIndependentGraph(const Runtime& rt,const Heap& heap,uintptr_t local,uintptr_t peer,int id){
    if(!IsolatedAnimationGraphs(heap,local,peer)||!LocalNodeIdle(heap,local)||
       heap.Read<int32_t>(local+0x388)<=0||ReadActiveCritical(heap,local).Valid())return {};
    const auto component=Component(heap,local),slots=Slots(heap,component);
    const auto pool=heap.Read<uintptr_t>(component+0x10);
    if(!slots||!heap.Contains(pool,0x74)||pool==heap.Read<uintptr_t>(Component(heap,peer)+0x10)||
       !heap.Contains(heap.Read<uintptr_t>(pool+0x10),0x10))return {};
    const auto vt=heap.Read<uintptr_t>(component);
    if(!InRange(rt.main.base(),rt.main.size(),vt,0x48)||
       !TextTarget(rt,rt.main.Addr(kComponentPlay))||
       !TextTarget(rt,rt.main.Addr(kAnimationKeyValid)))return {};
    uintptr_t wrapper=0;std::memcpy(&wrapper,reinterpret_cast<const void*>(vt+0x40),8);
    if(wrapper!=rt.main.Addr(kComponentPlay))return {};
    // The previous one-shot may retain a nonterminal state even after its
    // real clock ends. Use the shared slot inspection rather than treating
    // a residual resolved ID as permanent ownership.
    const auto entrySlots=InspectEntrySlots(heap,component,id);
    if(entrySlots.pending||entrySlots.occupied||entrySlots.matching)return {};
    if(!(Call<int>(rt,kAnimationKeyValid,pool,id)&1))return {};
    return {component,slots,pool};
}
inline LocalGraph ReadyGraph(const Runtime& rt,const Heap& heap,uintptr_t local,uintptr_t peer,int id){
    const auto live=ReadLivePlayerTable(rt,heap);
    if(!live||live.local!=local||!RegisteredMimic(rt,heap,live,peer))return {};
    return ReadyIndependentGraph(rt,heap,local,peer,id);
}
// The native actor update (2d152c) can call 2de650 before the
// asynchronous animation consumer resolves either returned handle.
// Protect only successfully submitted independent reactions. Reuse
// PlaybackWatch for the bounded pending and confirmed-track ownership.
// No native animation is synthesized;
// no locomotion, HP, node state or transform is written by this guard.
inline std::atomic<bool> recipientCleanupHook{false};
inline std::atomic<unsigned> recipientStartupArmed{0},recipientStartupDeferred{0},recipientStartupReleased{0},
    recipientStartupTimedOut{0},recipientStartupInvalid{0},recipientPlaybackDeferred{0},
    playbackConflicts{0},playbackCapacityRejected{0};
struct RecipientStartup {
    uintptr_t local=0,profile=0,manager=0,entries=0,peer=0,peerProfile=0,sourceComponent=0,sourceSlots=0;
    LocalGraph graph{};
    int32_t peerKey=-1,id=-1,sourceId=-1,sourceSlot=-1,sourceToken=-1;
    Clock::time_point at{};
    PlaybackWatch watch{};
    uint32_t sourceParam=0xffffffffu,entityHandle=0xffffffffu;
    uintptr_t sourceNode=0,sourceRow=0;
    bool entity=false;
};
// One bounded table for the local player and the five possible replicas.
// Both participants are exclusive, even when their roles are reversed.
inline constexpr size_t kPlaybackCapacity=6;
struct PlaybackSlot {
    std::atomic<uintptr_t> published{0};
    RecipientStartup lease{};
    uint64_t serial=0;
};
struct PlaybackTicket {
    size_t index=kPlaybackCapacity;
    uint64_t serial=0;
    explicit operator bool()const{return index<kPlaybackCapacity&&serial!=0;}
};
inline std::mutex recipientStartupMutex;
inline std::array<PlaybackSlot,kPlaybackCapacity> playbackSlots{};
inline uint64_t playbackSerial=0;
inline std::atomic<unsigned> playbackUsed{0},playbackPeak{0};
inline bool RecipientHandles(const Heap& heap,uintptr_t actor,int id){
    if(!heap.Contains(actor,0x510)||id<0)return false;
    const auto a=heap.Read<std::array<uint32_t,2>>(actor+0x14c),b=heap.Read<std::array<uint32_t,2>>(actor+0x154);
    return int32_t(a[0])==id&&a[1]==28&&int32_t(b[0])==id&&b[1]==12;
}
inline void ClearPlaybackLocked(PlaybackSlot& slot){
    if(!slot.serial)return;
    slot.published.store(0,std::memory_order_release);slot.lease={};slot.serial=0;
    playbackUsed.fetch_sub(1,std::memory_order_release);
}
inline void SweepPlaybackLocked(Clock::time_point now){
    for(auto& slot:playbackSlots){
        if(!slot.serial)continue;
        const auto age=std::chrono::duration_cast<std::chrono::milliseconds>(now-slot.lease.at).count();
        if(!slot.lease.watch.Busy(age)||(!slot.published.load(std::memory_order_relaxed)&&!Fresh(age,300))){
            ClearPlaybackLocked(slot);++recipientStartupTimedOut;
        }
    }
}
inline bool PlaybackConflict(const RecipientStartup& a,const RecipientStartup& b){
    return a.local==b.local||a.local==b.peer||a.peer==b.local||a.peer==b.peer||
           a.graph.component==b.graph.component||a.sourceComponent==b.sourceComponent||
           a.graph.component==b.sourceComponent||a.sourceComponent==b.graph.component||
           a.graph.slots==b.graph.slots||a.sourceSlots==b.sourceSlots||
           a.graph.slots==b.sourceSlots||a.sourceSlots==b.graph.slots;
}
inline PlaybackTicket ReservePlayback(RecipientStartup lease){
    if(!lease.local||!lease.peer||lease.local==lease.peer||!netEnabled.load()||
       lease.sourceToken<0||!lease.graph.component||!lease.graph.slots||!lease.sourceComponent||!lease.sourceSlots)return {};
    std::lock_guard lock(recipientStartupMutex);
    if(!netEnabled.load())return {};
    const auto now=Clock::now();
    SweepPlaybackLocked(now);
    size_t free=kPlaybackCapacity;
    for(size_t i=0;i<playbackSlots.size();++i){
        const auto& slot=playbackSlots[i];
        if(!slot.serial){if(free==kPlaybackCapacity)free=i;continue;}
        if(PlaybackConflict(slot.lease,lease)){++playbackConflicts;return {};}
    }
    if(free==kPlaybackCapacity){++playbackCapacityRejected;return {};}
    if(++playbackSerial==0)++playbackSerial;
    auto& slot=playbackSlots[free];
    lease.at=now;lease.watch.Begin(lease.sourceToken,0);
    slot.lease=lease;slot.serial=playbackSerial;
    const auto used=playbackUsed.fetch_add(1,std::memory_order_release)+1;
    if(used>playbackPeak.load(std::memory_order_relaxed))playbackPeak.store(used,std::memory_order_relaxed);
    return {free,slot.serial};
}
inline bool PlaybackReservationCurrent(PlaybackTicket ticket){
    if(!ticket||!netEnabled.load())return false;
    std::lock_guard lock(recipientStartupMutex);
    const auto& slot=playbackSlots[ticket.index];
    const auto age=std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now()-slot.lease.at).count();
    return slot.serial==ticket.serial&&!slot.published.load(std::memory_order_relaxed)&&Fresh(age,300);
}
inline bool CompletePlayback(PlaybackTicket ticket,bool publish){
    if(!ticket)return false;
    std::lock_guard lock(recipientStartupMutex);
    auto& slot=playbackSlots[ticket.index];
    if(slot.serial!=ticket.serial)return false; // stale completion cannot affect a reused slot
    const auto age=std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now()-slot.lease.at).count();
    if(!publish||!netEnabled.load()||!Fresh(age,300)){
        ClearPlaybackLocked(slot);return false;
    }
    slot.published.store(slot.lease.local,std::memory_order_release);++recipientStartupArmed;return true;
}
inline void CancelRecipientStartup(uintptr_t peer){
    if(!peer||!playbackUsed.load(std::memory_order_acquire))return;
    std::lock_guard lock(recipientStartupMutex);
    for(auto& slot:playbackSlots)
        if(slot.serial&&(slot.lease.peer==peer||slot.lease.local==peer)){
            ClearPlaybackLocked(slot);++recipientStartupReleased;
        }
}
inline void CancelEntityPlayback(uintptr_t source=0){
    if(!playbackUsed.load(std::memory_order_acquire))return;
    std::lock_guard lock(recipientStartupMutex);
    for(auto& slot:playbackSlots)
        if(slot.serial&&slot.lease.entity&&(!source||slot.lease.peer==source)){
            ClearPlaybackLocked(slot);++recipientStartupReleased;
        }
}
inline void CancelAllPlayback(){
    if(!playbackUsed.load(std::memory_order_acquire))return;
    std::lock_guard lock(recipientStartupMutex);
    for(auto& slot:playbackSlots)if(slot.serial){ClearPlaybackLocked(slot);++recipientStartupReleased;}
}
inline RecipientStartup MakePlaybackLease(const Runtime& rt,const Heap& heap,uintptr_t recipient,uintptr_t sourceActor,
                                           LocalGraph graph,int id,const Timeline& source,
                                           const native_pair::EntityClaim& claim={}){
    if(!netEnabled.load()||source.token<0||!SpecialSlot(source.slot)||!LocalNodeIdle(heap,recipient)||
       !IsolatedAnimationGraphs(heap,recipient,sourceActor))return {};
    const auto live=ReadLivePlayerTable(rt,heap);
    if(!live||!heap.Contains(live.manager,0x548)||heap.Read<int32_t>(live.manager+0x544)!=0||
       heap.Read<int32_t>(recipient+0x388)<=0||heap.Read<int32_t>(sourceActor+0x388)<=0||
       Component(heap,recipient)!=graph.component||Slots(heap,graph.component)!=graph.slots||
       heap.Read<uintptr_t>(graph.component+0x10)!=graph.pool)return {};
    if(claim){
        const auto current=native_pair::ReadEntityClaim(rt,heap,sourceActor);
        if(current.actor!=recipient||current.source.address!=claim.source.address||
           current.source.param!=claim.source.param||current.source.partner!=claim.source.partner||
           current.source.parameter!=claim.source.parameter||current.source.state!=claim.source.state||
           !ActiveInitiatorState(current.source.state))return {};
    }else if(live.local!=recipient||!RegisteredMimic(rt,heap,live,sourceActor))return {};
    const auto sc=Component(heap,sourceActor),ss=Slots(heap,sc);
    if(!ss||ExactTrack(heap,sourceActor,source.id,source.slot).token!=source.token)return {};
    RecipientStartup lease{recipient,live.profile,live.manager,live.entries,sourceActor,heap.Read<uintptr_t>(sourceActor+0x508),
        sc,ss,graph,heap.Read<int32_t>(sourceActor+0x500),id,source.id,source.slot,source.token};
    if(claim){
        lease.entity=true;lease.sourceParam=claim.source.param;lease.entityHandle=claim.source.partner;
        lease.sourceNode=claim.source.address;lease.sourceRow=claim.source.parameter;
    }
    return lease;
}
// Reserve both participants before dispatch, but never hold the table lock
// across guest calls. The ticket prevents late completion after reset/reuse.
template<class Permit>
inline PlayResult SubmitProtectedPlayback(const Runtime& rt,const Heap& heap,uintptr_t recipient,uintptr_t sourceActor,
                                           int id,LocalGraph graph,const Timeline& source,
                                           const native_pair::EntityClaim& claim,Permit permit){
    if(claim&&!recipientCleanupHook.load())return PlayResult::PreflightRejected;
    const auto lease=MakePlaybackLease(rt,heap,recipient,sourceActor,graph,id,source,claim);
    const auto ticket=ReservePlayback(lease);
    if(!ticket)return PlayResult::PreflightRejected;
    const auto result=DispatchRecipient(rt,heap,recipient,id,graph.component,[&]{
        if(!PlaybackReservationCurrent(ticket))return false;
        const auto current=MakePlaybackLease(rt,heap,recipient,sourceActor,graph,id,source,claim);
        return current.local==recipient&&current.manager==lease.manager&&current.entries==lease.entries&&
            current.profile==lease.profile&&current.peerProfile==lease.peerProfile&&current.peerKey==lease.peerKey&&
            current.sourceComponent==lease.sourceComponent&&current.sourceSlots==lease.sourceSlots&&
            permit()&&PlaybackReservationCurrent(ticket);
    });
    const bool publish=result==PlayResult::Submitted&&recipientCleanupHook.load()&&RecipientHandles(heap,recipient,id);
    CompletePlayback(ticket,publish);
    return result;
}
inline bool ObservePlaybackLocked(const Runtime& rt,const Heap& heap,PlaybackSlot& selected,bool cleanup){
    auto& lease=selected.lease;
    const bool entity=lease.entity;
    const auto actor=lease.local;
    if(!actor)return false;
    const auto clear=[&](){ClearPlaybackLocked(selected);};
    const auto age=std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now()-lease.at).count();
    if(!lease.watch.Busy(age)){
        clear();++recipientStartupTimedOut;return false;
    }
    const auto live=ReadLivePlayerTable(rt,heap);
    const auto claim=entity?native_pair::ReadEntityClaim(rt,heap,lease.peer):native_pair::EntityClaim{};
    const bool pairIdentity=entity?
        (claim.actor==actor&&claim.source.param==lease.sourceParam&&claim.source.partner==lease.entityHandle&&
         claim.source.address==lease.sourceNode&&claim.source.parameter==lease.sourceRow&&
         ActiveInitiatorState(claim.source.state)&&
         heap.Read<uintptr_t>(lease.peer+0x508)==lease.peerProfile&&heap.Read<int32_t>(lease.peer+0x500)==lease.peerKey&&
         IsolatedAnimationGraphs(heap,actor,lease.peer)):
        (live.local==lease.local&&RegisteredMimic(rt,heap,live,lease.peer,lease.peerProfile,lease.peerKey)&&
         IsolatedAnimation(rt,heap,actor,lease.peer));
    const bool identity=netEnabled.load()&&live&&live.profile==lease.profile&&
        live.manager==lease.manager&&live.entries==lease.entries&&heap.Contains(live.manager,0x548)&&
        heap.Read<int32_t>(live.manager+0x544)==0&&pairIdentity&&LocalNodeIdle(heap,actor)&&
        heap.Read<int32_t>(actor+0x388)>0&&heap.Read<int32_t>(lease.peer+0x388)>0&&
        Component(heap,actor)==lease.graph.component&&Slots(heap,lease.graph.component)==lease.graph.slots&&
        heap.Read<uintptr_t>(lease.graph.component+0x10)==lease.graph.pool&&
        Component(heap,lease.peer)==lease.sourceComponent&&Slots(heap,lease.sourceComponent)==lease.sourceSlots;
    if(!identity||!RecipientHandles(heap,actor,lease.id)){
        clear();++recipientStartupInvalid;return false;
    }
    const auto action=heap.Read<uintptr_t>(actor+0x20);
    const auto source=ExactTrackForToken(heap,lease.peer,lease.sourceId,lease.sourceSlot,lease.sourceToken);
    if(!heap.Contains(action,4,4)||heap.Read<int32_t>(action)!=lease.id||source.token!=lease.sourceToken){
        clear();++recipientStartupInvalid;return false;
    }
    bool pending=false,conflicting=false;
    int token28=-1,token12=-1;
    for(int slot:{28,12}){
        const auto record=lease.graph.slots+size_t(slot)*0xa8;
        const bool queued=heap.Read<uint8_t>(record+0xa1)!=0;
        const auto request=heap.Read<int32_t>(record);
        const auto timeline=ExactTrack(heap,actor,lease.id,slot);
        pending|=queued&&request==lease.id;
        (slot==28?token28:token12)=timeline.token;
        if(request!=lease.id){
            const auto foreign=ReadTimeline(heap,lease.graph.component,slot);
            const bool active=foreign.id>=0&&foreign.id!=lease.id&&foreign.state>=0&&foreign.state<3&&
                (foreign.loop||!std::isfinite(foreign.time)||!std::isfinite(foreign.duration)||foreign.duration<=0.f||
                 foreign.time<0.f||foreign.time<foreign.duration-.035f);
            // Retained terminal IDs are not competing requests.
            conflicting|=ForeignRecipientSlot(false,queued,active);
        }
    }
    const auto protection=ProtectOwnedPlayback(lease.watch,age,token28,token12,
                                               source.token,pending,conflicting);
    if(protection==PlaybackProtection::Release){
        clear();++recipientStartupReleased;return false;
    }
    if(cleanup){
        if(protection==PlaybackProtection::Active)++recipientPlaybackDeferred;
        else ++recipientStartupDeferred;
    }
    return true;
}

inline bool HoldRecipientCleanup(const Runtime& rt,uintptr_t actor){
    if(!actor)return false;
    bool published=false;
    for(const auto& slot:playbackSlots)
        if(slot.published.load(std::memory_order_acquire)==actor){published=true;break;}
    if(!published)return false;
    // No guest calls hold this lock. Only a protected actor takes it.
    std::lock_guard lock(recipientStartupMutex);
    Heap heap;
    for(auto& slot:playbackSlots)
        if(slot.serial&&slot.published.load(std::memory_order_relaxed)==actor)
            return ObservePlaybackLocked(rt,heap,slot,true);
    return false;
}
// Release completed or invalid playback even if the native cleanup hook is
// never called again. Bounded, frame-owned maintenance; no guest calls.
inline void MaintainPlayback(const Runtime& rt,const Heap& heap){
    bool active=false;
    for(const auto& slot:playbackSlots)
        if(slot.published.load(std::memory_order_acquire)){active=true;break;}
    if(!active)return;
    std::lock_guard lock(recipientStartupMutex);
    SweepPlaybackLocked(Clock::now());
    for(auto& slot:playbackSlots)
        if(slot.serial&&slot.published.load(std::memory_order_relaxed))
            ObservePlaybackLocked(rt,heap,slot,false);
}
// An independently missing recipient node is not a reason to fabricate
// reciprocal evidence. Only a real initiator claim, exact local ThrowParam
// row and actual playing source track may authorize a visual request.
inline std::atomic<unsigned> detachedEntityAttempts{0},detachedEntitySubmitted{0};
inline PhaseTrack DetachedEntitySource(const Runtime& rt,const Heap& heap,uintptr_t player,
                                        const native_pair::EntityClaim& claim){
    if(!claim||!ActiveInitiatorState(claim.source.state)||
       !LocalNodeIdle(heap,claim.actor)||heap.Read<int32_t>(player+0x388)<=0||
       heap.Read<int32_t>(claim.actor+0x388)<=0)return {};
    const auto base=ReadPlan(rt,heap,int32_t(claim.source.param),claim.source.parameter);
    return CapturePairedTrack(heap,player,base,claim.source.state,28);
}
inline bool EntityPresentationOwned(const Runtime& rt,const Heap& heap,uintptr_t player){
    if(native_pair::ReadEntity(rt,heap,player))return true;
    const auto claim=native_pair::ReadEntityClaim(rt,heap,player);
    return DetachedEntitySource(rt,heap,player,claim).track.token>=0;
}
inline void RepairDetachedEntity(const Runtime& rt,const Heap& heap,uintptr_t player,
                                 const native_pair::EntityClaim& claim,VisualRepair& repair,int64_t now){
    if(!recipientCleanupHook.load()||!netEnabled.load()||!claim)return;
    const auto entity=claim.actor;
    const auto source=DetachedEntitySource(rt,heap,player,claim);
    if(source.phase<0||source.track.token<0)return;
    const auto base=ReadPlan(rt,heap,int32_t(claim.source.param),claim.source.parameter);
    const auto plan=PhasePlan(base,source.phase);
    if(!plan.Valid()||!repair.ObservePhase(int32_t(claim.source.param),source.phase,now))return;
    const auto slots=InspectEntrySlots(heap,Component(heap,entity),plan.recipient);
    if(slots.active){repair.MarkObserved();return;}
    if(!repair.Ready(now,source.track.time,slots.pending,slots.occupied,slots.matching))return;
    const auto graph=ReadyIndependentGraph(rt,heap,entity,player,plan.recipient);
    if(!graph.component)return;
    const auto permit=[&](){
        const auto current=native_pair::ReadEntityClaim(rt,heap,player);
        if(!netEnabled.load()||current.actor!=entity||current.source.address!=claim.source.address||
           current.source.param!=claim.source.param||current.source.parameter!=claim.source.parameter||
           current.source.partner!=claim.source.partner||!LocalNodeIdle(heap,entity)||
           !IsolatedAnimationGraphs(heap,entity,player))return false;
        const auto verified=DetachedEntitySource(rt,heap,player,current);
        const auto checked=ReadPlan(rt,heap,int32_t(current.source.param),current.source.parameter);
        const auto candidate=PhasePlan(checked,verified.phase);
        const auto entry=InspectEntrySlots(heap,graph.component,plan.recipient);
        return verified.phase==source.phase&&verified.track.token==source.track.token&&
            verified.track.id==source.track.id&&verified.track.time<=.70f&&
            candidate.Valid()&&candidate.initiator==plan.initiator&&candidate.recipient==plan.recipient&&
            Component(heap,entity)==graph.component&&Slots(heap,graph.component)==graph.slots&&
            heap.Read<uintptr_t>(graph.component+0x10)==graph.pool&&
            !entry.pending&&!entry.occupied&&!entry.matching;
    };
    const auto result=SubmitProtectedPlayback(rt,heap,entity,player,plan.recipient,graph,source.track,claim,permit);
    if(result!=PlayResult::PreflightRejected){
        repair.attempted=true;++detachedEntityAttempts;
        if(result==PlayResult::Submitted){repair.submitted=true;++detachedEntitySubmitted;}
    }
}
// Reuse the same occurrence ledger for reciprocal and independent repair.
// Never send a player-directed animation request to an unresolved entity.
inline void RepairEntityInteraction(const Runtime& rt,const Heap& heap,uintptr_t player,
                                     const native_pair::EntityClaim& claim,VisualRepair& repair,int64_t now,
                                     int& lastUnpairedToken){
    if(!claim){repair={};lastUnpairedToken=-1;return;}
    const auto reciprocal=native_pair::ReadEntity(rt,heap,player);
    if(reciprocal.actor==claim.actor){
        if(ActiveFromInitiator(reciprocal.pair.Evidence()))
            RepairEntityTarget(rt,heap,player,claim.actor,repair,now,lastUnpairedToken);
        else if(ActiveFromRecipient(reciprocal.pair.Evidence()))
            RepairEntityRecipient(rt,heap,player,claim.actor,repair,now,lastUnpairedToken);
        else {repair={};lastUnpairedToken=-1;}
    }else RepairDetachedEntity(rt,heap,player,claim,repair,now);
}
inline std::string RecipientStartupStatus(){
    return "\nRecipient startup · cleanup hook "+std::string(recipientCleanupHook.load()?"ON":"OFF")+
        " · armed "+std::to_string(recipientStartupArmed.load())+
        " · deferred "+std::to_string(recipientStartupDeferred.load())+
        " · active protected "+std::to_string(recipientPlaybackDeferred.load())+
        " · detached entity attempts "+std::to_string(detachedEntityAttempts.load())+
        " · detached entity submitted "+std::to_string(detachedEntitySubmitted.load())+
        " · released "+std::to_string(recipientStartupReleased.load())+
        " · timeout "+std::to_string(recipientStartupTimedOut.load())+
        " · invalid "+std::to_string(recipientStartupInvalid.load())+
        " · slots "+std::to_string(playbackUsed.load())+"/"+std::to_string(kPlaybackCapacity)+
        " · peak "+std::to_string(playbackPeak.load())+
        " · conflicts "+std::to_string(playbackConflicts.load())+
        " · capacity rejected "+std::to_string(playbackCapacityRejected.load());
}
// Only submit the original recipient clip to the two documented slots.
// No ThrowNode initialization, transform, HP, controller flags or native
// hit calls. The game may override these ordinary animation requests.
template<class Permit>
inline PlayResult SubmitLocal(const Runtime& rt,const Heap& heap,uintptr_t local,
                              uintptr_t peer,int id,LocalGraph graph,const Timeline& source,Permit permit){
    const auto checked=ReadyGraph(rt,heap,local,peer,id);
    if(!checked.component||checked.component!=graph.component||
       checked.slots!=graph.slots||checked.pool!=graph.pool)return PlayResult::PreflightRejected;
    return SubmitProtectedPlayback(rt,heap,local,peer,id,graph,source,{},permit);
}
}
