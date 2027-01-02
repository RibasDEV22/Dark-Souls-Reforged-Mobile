#include "runtime/mimic_animation/animation_native.h"
#include "runtime/mimic_animation/animation_probe_policy.h"
#include "runtime/mimic_death/death_controller.h"
#include "runtime/mimic_animation/animation_trigger_playback.h"
#include "runtime/mimic_animation/animation_trigger_release.h"
#include "runtime/hybrid_animation/action_handoff.h"
#include "runtime/hybrid_animation/critical_capture.h"
#include "runtime/mimic_animation/animation_continuous_playback.h"
#include "runtime/mimic_animation/pair_clip_runtime.h"
#include <utility>

namespace dsr::player_mimic::animation {
namespace {
struct RemoteAnimationProbe {
    bool valid=false,passive=false,controllerBound=false;
    int selectionOwner=-1;
    uint32_t protectedMask=0;
    uint32_t nativeConsumeTicks=0,manualConsumeTicks=0;
    uint32_t nativeConsumeDelta=0,manualConsumeDelta=0;
    int ageMs=-1;
    std::array<int,2> sourceId{-1,-1},sourceSlot{-1,-1},sourceRequest{-1,-1};
    std::array<int,2> sourceRateMilli{-1,-1},sourceToken{-1,-1},phaseSlowSamples{-1,-1};
    std::array<int,2> layerId{-1,-1},layerSlot{-1,-1},writerClip{-1,-1};
    std::array<int,2> trackId{-1,-1},trackToken{-1,-1},trackState{-1,-1},trackTimeMs{-1,-1},trackLoop{-1,-1};
    std::array<int,2> handleId{-1,-1},handleSlot{-1,-1};
    std::array<int,2> handleRequest{-1,-1},handleBinding{-1,-1};
    std::array<int,2> handleTrackId{-1,-1},handleTrackToken{-1,-1},handleTrackState{-1,-1};
    std::array<int,2> handleTrackTimeMs{-1,-1},handleTrackDurationMs{-1,-1},handleTrackLoop{-1,-1};
    std::array<int,2> handleClockStatus{-1,-1},handleClockDeltaMs{-1,-1},handleClockWindowMs{-1,-1};
    std::array<int,2> posePipelineStatus{-1,-1};
    std::array<int,2> triggerId{-1,-1},triggerRequested{-1,-1},triggerRemainingMs{-1,-1},triggerSourceLayer{-1,-1};
    std::array<int,2> triggerSourceToken{-1,-1},phaseAlignedSourceToken{-1,-1},phaseAlignedTrackToken{-1,-1};
    std::array<int,2> triggerProgressToken{-1,-1},triggerProgressAgeMs{-1,-1},triggerProgressSampleAgeMs{-1,-1};
    std::array<bool,2> triggerSourceHandoffConfirmed{},triggerProgressStalled{};
    uint32_t actionMask=0;
    int graphDecision=-1,nativeTickAgeMs=-1,localTickAgeMs=-1,graphIntervalMs=0,graphStepMilli=-1;
    uint64_t graphSourceTick=0,graphLastManualSourceTick=0;
    Clock::time_point graphUpdated{},updated{};
};
std::array<RemoteAnimationProbe,kNetPeers> remoteAnimationProbes{};
std::mutex remoteAnimationProbeMutex;
// Frame-thread throttle kept outside RemoteState so playback resets cannot erase it.
std::array<Clock::time_point,kNetPeers> remoteAnimationProbeNext{};
enum class RemoteGraphDecision : int {
    GraphInvalid,HookUnavailable,SpawnGrace,NoSourceTick,SourceTickAlreadyUsed,
    NativeTickRecent,ControllerInvalid,VTableMismatch,PoolInvalid,LocalTickStale,InvalidStep,ManualUpdate
};
const char* RemoteGraphDecisionName(int value){
    switch(static_cast<RemoteGraphDecision>(value)){
        case RemoteGraphDecision::GraphInvalid:return "graph-invalid";
        case RemoteGraphDecision::HookUnavailable:return "hook-off";
        case RemoteGraphDecision::SpawnGrace:return "spawn-grace";
        case RemoteGraphDecision::NoSourceTick:return "no-source-tick";
        case RemoteGraphDecision::SourceTickAlreadyUsed:return "source-tick-used";
        case RemoteGraphDecision::NativeTickRecent:return "native-tick-recent";
        case RemoteGraphDecision::ControllerInvalid:return "controller-invalid";
        case RemoteGraphDecision::VTableMismatch:return "vtable-mismatch";
        case RemoteGraphDecision::PoolInvalid:return "pool-invalid";
        case RemoteGraphDecision::LocalTickStale:return "local-tick-stale";
        case RemoteGraphDecision::InvalidStep:return "invalid-step";
        case RemoteGraphDecision::ManualUpdate:return "manual-update";
    }
    return "unknown";
}
void RecordRemoteGraphDecision(size_t index,RemoteGraphDecision reason,int64_t stamp,int64_t lastRemote,
                               int64_t lastLocal,int intervalMs,uint64_t sourceTick,
                               uint64_t lastManualSourceTick,float step,Clock::time_point now){
    if(index>=remoteAnimationProbes.size())return;
    std::lock_guard lock(remoteAnimationProbeMutex);
    auto& probe=remoteAnimationProbes[index];
    if(probe.graphUpdated!=Clock::time_point{}&&
       now-probe.graphUpdated<std::chrono::milliseconds(250))return;
    probe.valid=true;
    probe.graphDecision=static_cast<int>(reason);
    probe.nativeTickAgeMs=lastRemote>0?int(std::clamp<int64_t>(stamp-lastRemote,-60000,60000)):-1;
    probe.localTickAgeMs=lastLocal>0?int(std::clamp<int64_t>(stamp-lastLocal,-60000,60000)):-1;
    probe.graphIntervalMs=intervalMs;
    probe.graphStepMilli=std::isfinite(step)?int(std::lround(step*1000.f)):-1;
    probe.graphSourceTick=sourceTick;
    probe.graphLastManualSourceTick=lastManualSourceTick;
    probe.graphUpdated=now;
}
void RecordRemoteAnimationProbe(const Heap& heap,uintptr_t entity,uintptr_t dc,size_t index,
                                const RemoteState& state,const NetState& snapshot,int64_t age,
                                uint32_t actionMask,Clock::time_point now,bool passive){
    if(index>=remoteAnimationProbes.size())return;
    RemoteAnimationProbe previousSample{};
    {
        std::lock_guard lock(remoteAnimationProbeMutex);
        previousSample=remoteAnimationProbes[index];
    }
    RemoteAnimationProbe probe{};
    probe.valid=true;
    probe.passive=passive||state.passiveOwnership;
    probe.ageMs=int(std::clamp<int64_t>(age,-1,60000));
    probe.actionMask=actionMask;
    probe.protectedMask=remoteProtected[index].load(std::memory_order_acquire);
    probe.nativeConsumeTicks=remoteTicks[index].load(std::memory_order_acquire);
    probe.manualConsumeTicks=remoteManualTicks[index].load(std::memory_order_acquire);
    probe.nativeConsumeDelta=probe.nativeConsumeTicks>=previousSample.nativeConsumeTicks?
        probe.nativeConsumeTicks-previousSample.nativeConsumeTicks:probe.nativeConsumeTicks;
    probe.manualConsumeDelta=probe.manualConsumeTicks>=previousSample.manualConsumeTicks?
        probe.manualConsumeTicks-previousSample.manualConsumeTicks:probe.manualConsumeTicks;
    probe.updated=now;
    const auto controller=Controller(heap,entity);
    probe.controllerBound=controller&&heap.Read<uintptr_t>(controller+8)==dc;
    const auto destinationSlots=Slots(heap,dc);
    const auto stamp=TickStamp();
    probe.selectionOwner=int(probe_policy::ClassifySelectionOwner(
        dc&&destinationSlots,probe.passive,state.ordinaryLeaseHeld,
        remoteLease[index].load(std::memory_order_acquire)>stamp));
    for(int layer=0;layer<2;++layer){
        const int idWord=layer==0?108:111;
        const int slotWord=layer==0?109:112;
        const int base=layer==0?113:118;
        const int sourceSlot=snapshot[slotWord];
        probe.sourceId[size_t(layer)]=snapshot[idWord];
        probe.sourceRateMilli[size_t(layer)]=snapshot[base+2];
        probe.sourceToken[size_t(layer)]=snapshot[base+4];
        probe.phaseSlowSamples[size_t(layer)]=int(state.phase[size_t(layer)].slowSamples);
        probe.sourceSlot[size_t(layer)]=sourceSlot;
        if(sourceSlot>=0&&sourceSlot<=28)
            probe.sourceRequest[size_t(layer)]=snapshot[8+sourceSlot];
        probe.layerId[size_t(layer)]=state.layerId[size_t(layer)];
        probe.layerSlot[size_t(layer)]=state.layerSlot[size_t(layer)];
        int targetSlot=state.layerSlot[size_t(layer)];
        if(targetSlot<0||targetSlot>28)targetSlot=sourceSlot;
        if(targetSlot>=0&&targetSlot<=28){
            const auto slot=size_t(targetSlot);
            probe.writerClip[size_t(layer)]=state.clips[slot];
            const auto track=ReadTimeline(heap,dc,targetSlot);
            probe.trackId[size_t(layer)]=track.id;
            probe.trackToken[size_t(layer)]=track.token;
            probe.trackState[size_t(layer)]=track.state;
            if(std::isfinite(track.time)&&track.time>=0.f)
                probe.trackTimeMs[size_t(layer)]=int(std::lround(track.time*1000.f));
            probe.trackLoop[size_t(layer)]=track.loop?1:0;
            const auto& trigger=state.playingTriggers[slot];
            probe.triggerId[size_t(layer)]=trigger.id;
            probe.triggerRequested[size_t(layer)]=trigger.requested;
            probe.triggerSourceLayer[size_t(layer)]=trigger.sourceLayer;
            probe.triggerSourceToken[size_t(layer)]=trigger.sourceToken;
            probe.phaseAlignedSourceToken[size_t(layer)]=trigger.phaseAlignedSourceToken;
            probe.phaseAlignedTrackToken[size_t(layer)]=trigger.phaseAlignedTrackToken;
            probe.triggerSourceHandoffConfirmed[size_t(layer)]=trigger.sourceHandoffConfirmed;
            if(trigger.deadline!=Clock::time_point{}){
                const auto remaining=std::chrono::duration_cast<std::chrono::milliseconds>(
                    trigger.deadline-now).count();
                probe.triggerRemainingMs[size_t(layer)]=int(std::clamp<int64_t>(remaining,-60000,60000));
            }
            // TriggerProgress is advanced by the release policy only after the
            // source handoff is corroborated. Expose its age and freshness,
            // without changing any stop/release decision.
            const auto& progress=trigger.progress;
            const auto progressStamp=TickStamp();
            if(progress.token>=0&&progress.since>=0&&progress.last>=0){
                const auto age=progressStamp-progress.since;
                const auto sampleAge=progressStamp-progress.last;
                if(age>=0&&sampleAge>=0&&sampleAge<=150){
                    probe.triggerProgressToken[size_t(layer)]=progress.token;
                    probe.triggerProgressAgeMs[size_t(layer)]=int(std::clamp<int64_t>(age,0,60000));
                    probe.triggerProgressSampleAgeMs[size_t(layer)]=int(std::clamp<int64_t>(sampleAge,0,60000));
                    probe.triggerProgressStalled[size_t(layer)]=age>=200;
                }
            }
        }
        const auto handle=probe.controllerBound?
            heap.Read<uint64_t>(controller+(layer==0?0x78:0x70)):uint64_t(0);
        if(probe.controllerBound){
            probe.handleId[size_t(layer)]=int32_t(uint32_t(handle));
            probe.handleSlot[size_t(layer)]=int32_t(uint32_t(handle>>32));
        }
        int requestId=-1;
        bool pending=false,trackActive=false;
        Timeline handleTrack{};
        const uint32_t rawHandleSlot=uint32_t(handle>>32);
        if(probe.controllerBound&&handle!=0&&rawHandleSlot<=28&&destinationSlots){
            const int slot=int(rawHandleSlot);
            const auto record=destinationSlots+size_t(slot)*0xa8;
            if(heap.Contains(record,0xa8)){
                requestId=heap.Read<int32_t>(record);
                pending=heap.Read<uint8_t>(record+0xa1)!=0;
                handleTrack=ReadTimeline(heap,dc,slot);
                trackActive=handleTrack.id>=0&&handleTrack.token>=0&&
                    handleTrack.state>=1&&handleTrack.state<3;
                probe.handleRequest[size_t(layer)]=requestId;
                probe.handleTrackId[size_t(layer)]=handleTrack.id;
                probe.handleTrackToken[size_t(layer)]=handleTrack.token;
                probe.handleTrackState[size_t(layer)]=handleTrack.state;
                probe.handleTrackLoop[size_t(layer)]=handleTrack.loop?1:0;
                if(std::isfinite(handleTrack.time)&&handleTrack.time>=0.f)
                    probe.handleTrackTimeMs[size_t(layer)]=int(std::lround(handleTrack.time*1000.f));
                if(std::isfinite(handleTrack.duration)&&handleTrack.duration>0.f)
                    probe.handleTrackDurationMs[size_t(layer)]=int(std::lround(handleTrack.duration*1000.f));
            }
        }
        using probe_policy::ClassifyHandleBinding;
        using probe_policy::HandleBinding;
        probe.handleBinding[size_t(layer)]=int(ClassifyHandleBinding(
            probe.controllerBound,handle,requestId,pending,trackActive));
        int elapsedMs=-1;
        if(previousSample.valid&&previousSample.updated!=Clock::time_point{}&&now>previousSample.updated){
            const auto elapsed=std::chrono::duration_cast<std::chrono::milliseconds>(
                now-previousSample.updated).count();
            elapsedMs=int(std::clamp<int64_t>(elapsed,-1,60000));
        }
        const probe_policy::TrackClockSample previousTrack{
            previousSample.handleTrackId[size_t(layer)],
            previousSample.handleTrackToken[size_t(layer)],
            previousSample.handleSlot[size_t(layer)],
            previousSample.handleTrackState[size_t(layer)],
            previousSample.handleTrackTimeMs[size_t(layer)],
            previousSample.handleTrackDurationMs[size_t(layer)],
            previousSample.handleTrackLoop[size_t(layer)]>0
        };
        const probe_policy::TrackClockSample currentTrack{
            handleTrack.id,handleTrack.token,int(rawHandleSlot),handleTrack.state,
            probe.handleTrackTimeMs[size_t(layer)],probe.handleTrackDurationMs[size_t(layer)],
            handleTrack.loop
        };
        const auto clock=probe_policy::ObserveTrackClock(previousTrack,currentTrack,elapsedMs);
        probe.handleClockStatus[size_t(layer)]=int(clock.status);
        probe.handleClockDeltaMs[size_t(layer)]=clock.deltaMs;
        probe.handleClockWindowMs[size_t(layer)]=clock.windowMs;
        probe.posePipelineStatus[size_t(layer)]=int(probe_policy::ClassifyPosePipeline(
            bool(dc&&destinationSlots),
            probe.nativeConsumeDelta>0||probe.manualConsumeDelta>0,
            probe.controllerBound,clock.status));
    }
    std::lock_guard lock(remoteAnimationProbeMutex);
    const auto& previous=remoteAnimationProbes[index];
    // Animation samples refresh more often than some graph decisions. Preserve
    // the independent watchdog record instead of erasing it with a fresh probe.
    probe.graphDecision=previous.graphDecision;
    probe.nativeTickAgeMs=previous.nativeTickAgeMs;
    probe.localTickAgeMs=previous.localTickAgeMs;
    probe.graphIntervalMs=previous.graphIntervalMs;
    probe.graphStepMilli=previous.graphStepMilli;
    probe.graphSourceTick=previous.graphSourceTick;
    probe.graphLastManualSourceTick=previous.graphLastManualSourceTick;
    probe.graphUpdated=previous.graphUpdated;
    remoteAnimationProbes[index]=probe;
}
// DS1 TAE keys: category*10000 + hand (3000/4000/5000) + action.
// Restrict to documented attack families; no rolls, locomotion, interactions
// or stop commands. Special moves outside this schema stay native.
bool OfflineAttackKey(int id){
    if(id<0)return false;
    const int suffix=id%10000,hand=suffix/1000,action=suffix%1000;
    if(hand<3||hand>5)return false;
    switch(action){
        case 0:case 1:case 2:case 5:case 6:case 7:
        // Whiff variants carry no reliable active attack window.
        case 100:case 105:case 300:case 301:case 305:case 306:
        case 310:case 315:case 500:case 505:case 600:case 605:
        case 640:case 645:case 900:case 905:return true;
        default:return false;
    }
}
void ReplayAnimations(const Runtime& rt,const Heap& heap,uintptr_t local,uintptr_t entity,LocalState& active,bool following,Clock::time_point now,const DefenseCatalog* reserved=nullptr) {
    if(!IsolatedAnimation(rt,heap,local,entity)){ClearAnimation();return;}
    const auto sc=Component(heap,local),dc=Component(heap,entity);
    const auto src=Slots(heap,sc),dst=Slots(heap,dc);
    const auto sp=SlotPool(heap,src),dp=SlotPool(heap,dst);
    animationResources.store((src?1u:0u)|(dst?2u:0u)|(sp?4u:0u)|(dp?8u:0u));
    if(!src || !dst || src==dst){ClearAnimation();return;}
    // Capture even if the destination resource table is not yet ready.
    if(animationSource.exchange(src)!=src){std::lock_guard lock(animationMutex);animationQueue.clear();}
    if(!sp||!dp)return;
    const auto ownsDestination=[&](){return IsolatedAnimation(rt,heap,local,entity)&&
        Component(heap,local)==sc&&Component(heap,entity)==dc&&
        Slots(heap,sc)==src&&Slots(heap,dc)==dst&&SlotPool(heap,dst)==dp;};
    // Capture resolved attack tracks as well as intercepted requests. The
    // source controller can choose a different request key or bypass a
    // captured call site. A new resolved one-shot is replayed once, never
    // per frame. Retain the bot's own equipment and stats.
    std::array<Timeline,2> observed{ReadTimeline(heap,sc,0),ReadTimeline(heap,sc,14)};
    for(size_t layer=0;layer<observed.size();++layer){
        const auto& t=observed[layer];
        if(t.id<0||t.token<0||!OfflineAttackKey(t.id)||t.loop||t.state<0||t.state>=3||t.time<0.f||t.time>.45f)continue;
        if(active.attackTrackToken[layer]==t.token&&active.attackTrackId[layer]==t.id)continue;
        const int slot=layer==0?0:14;
        const auto key=heap.Read<int32_t>(src+size_t(slot)*0xa8);
        if(reserved&&reserved->Contains({slot,key}))continue;
        const int request=OfflineAttackKey(key)&&Call<int>(rt,kAnimationKeyValid,dp,key)?key:t.id;
        if(!Call<int>(rt,kAnimationKeyValid,dp,request))continue;
        if(active.lastEvents[slot]!=Clock::time_point{}&&now-active.lastEvents[slot]<std::chrono::milliseconds(200))continue;
        const auto current=ReadTimeline(heap,dc,slot);
        const auto record=dst+size_t(slot)*0xa8;
        if(heap.Read<int32_t>(record)==request&&
           pair_clip::KeepLiveOneShot(heap.Read<uint8_t>(record+0xa1)!=0,current.id>=0,current.state,current.loop)){
            active.attackTrackToken[layer]=t.token;active.attackTrackId[layer]=t.id;continue;
        }
        if(!ownsDestination())return;
        const auto handle=Call<uint64_t>(rt,kComponentPlay,dc,request,slot,0,0,.1f);
        active.attackTrackToken[layer]=t.token;active.attackTrackId[layer]=t.id;
        if(uint32_t(handle>>32)>28){++animationSkipped;continue;}
        active.lastEvents[slot]=now;active.lastEventIds[slot]=request;
        ++animationReplayed;
    }
    std::deque<AnimationCommand> due;
    {
        std::lock_guard lock(animationMutex);
        const auto delay=following?kFollowDelay:std::chrono::milliseconds(0);
        while(!animationQueue.empty()&&animationQueue.front().time+delay<=now){
            due.push_back(animationQueue.front());animationQueue.pop_front();
        }
    }
    for(const auto& cmd:due){
        if(cmd.source!=src||now-cmd.time>std::chrono::milliseconds(300)||
           (reserved&&reserved->Contains({cmd.slot,cmd.key}))||!OfflineAttackKey(cmd.key)||(cmd.flag&1)||cmd.kind==AnimationCommand::Kind::Overlay){
            ++animationSkipped;continue;
        }
        if(cmd.key>=0&&!Call<int>(rt,kAnimationKeyValid,dp,cmd.key)){
            const unsigned n=++resourceRejected;
            if(n<=8 || n%100==0)LOGW("PlayerMimic","animation resource unavailable id=%d slot=%d local=%d",cmd.key,cmd.slot,Call<int>(rt,kAnimationKeyValid,sp,cmd.key));
            ++animationSkipped;continue;
        }
        const int slot=cmd.slot;
        if(slot<0||slot>28){++animationSkipped;continue;}
        // 97388 sets dirty=1 and resets blend/time-related scalar fields every
        // time it is called. Repeating the same command can starve playback.
        const auto& last=active.lastCommands[slot];
        const auto record=dst+size_t(slot)*0xa8;
        const auto playing=ReadTimeline(heap,dc,slot);
        // The resolved-track sampler and request hook may observe the same
        // action at different times. Never dirty an already live one-shot.
        if(heap.Read<int32_t>(record)==cmd.key&&
           pair_clip::KeepLiveOneShot(heap.Read<uint8_t>(record+0xa1)!=0,playing.id>=0,playing.state,playing.loop)){
            ++suppressedRepeats;continue;
        }
        if(active.lastEventIds[slot]==cmd.key&&active.lastEvents[slot]!=Clock::time_point{}&&
           now-active.lastEvents[slot]<std::chrono::milliseconds(200)){++suppressedRepeats;continue;}
        if(last && last->key==cmd.key && last->kind==cmd.kind &&
            last->flag==cmd.flag && last->variant==cmd.variant &&
            last->overlayIndex==cmd.overlayIndex &&
            std::abs(last->blend-cmd.blend)<0.001f && std::abs(last->rate-cmd.rate)<0.001f &&
            heap.Read<int32_t>(record)==cmd.key&&
            now-active.lastEvents[slot]<std::chrono::milliseconds(180)){
            ++suppressedRepeats;
            continue;
        }
        if(cmd.key<0&&active.lastEvents[slot]==Clock::time_point{})continue; // only clear slots we mirrored
        uint64_t handle=0;
        if(!ownsDestination())return;
        switch(cmd.kind){
        case AnimationCommand::Kind::Simple: handle=Call<uint64_t>(rt,kNativePlaySimple,dst,cmd.key,slot,cmd.flag);break;
        case AnimationCommand::Kind::Overlay: handle=Call<uint64_t>(rt,kNativePlayOverlay,dst,cmd.key,slot,cmd.flag,cmd.variant,cmd.overlayIndex,cmd.rate);break;
        case AnimationCommand::Kind::Normal: handle=Call<uint64_t>(rt,kNativePlay,dst,cmd.key,slot,cmd.flag,cmd.variant,cmd.blend,cmd.rate);break;
        }
        if(uint32_t(handle>>32)>28){++animationSkipped;continue;}
        active.lastEvents[slot]=now;active.lastEventIds[slot]=cmd.key;active.lastReplay=now;
        active.lastCommands[slot]=cmd;
        ++animationReplayed;
        LOGI("PlayerMimic","animation native id=%d slot=%d handle=%llx",cmd.key,slot,static_cast<unsigned long long>(handle));
    }
}
void MirrorClips(const Runtime& rt,const Heap& heap,uintptr_t local,uintptr_t entity,LocalState& active,bool following,Clock::time_point now) {
    if(!IsolatedAnimation(rt,heap,local,entity))return;
    const auto sc=Component(heap,local),dc=Component(heap,entity);
    const auto src=Slots(heap,sc),dst=Slots(heap,dc),dp=SlotPool(heap,dst);
    if(!sc||!dc||!src||!dst||src==dst||!dp)return;
    const auto ownsDestination=[&](){return IsolatedAnimation(rt,heap,local,entity)&&
        Component(heap,local)==sc&&Component(heap,entity)==dc&&
        Slots(heap,sc)==src&&Slots(heap,dc)==dst&&SlotPool(heap,dst)==dp;};
    auto read=[&](uint64_t p,void* out,size_t n){
        if(!heap.Contains(p,n,1))return false;
        memcpy(out,reinterpret_cast<const void*>(p),n);return true;
    };
    auto ids=player_reader::ReadAnimationIds(sc,heap.base,heap.size,read);
    const auto controller=Controller(heap,local);
    std::array<int32_t,2> slots{-1,-1};
    if(controller){
        for(int i=0;i<2;++i){
            const auto h=heap.Read<std::array<uint32_t,2>>(controller+0x70+i*8);
            if(h[1]<=28&&heap.Read<uint32_t>(src+h[1]*0xa8)==h[0])slots[i]=int32_t(h[1]);
        }
    }
    // The native multiplayer sender uses the behavior animation ID if the
    // lower layer has no resolved clip. Native full-body requests at 2c77bc
    // and 2c77e4 use the paired slots 0 / 14.
    if(ids[1]<0 || slots[1]<0){
        const int id=Locomotion(rt,heap,sc);
        if(id>=0){ids[1]=id;slots[1]=0;}
        else {
            // Slot 0/14 pair used by the native full-body state machine. If
            // both agree and the local dictionary recognizes the request, this
            // is a safer fallback than a guessed walk/idle ID.
            const auto requested=RequestedId(heap,sc,0), paired=RequestedId(heap,sc,14);
            const auto sp=SlotPool(heap,src);
            if(requested>=0 && requested==paired && sp && Call<int>(rt,kAnimationKeyValid,sp,requested)){
                ids[1]=requested;slots[1]=0;
            }
        }
    }
    std::array<bool,2> loops{};
    for(int i=0;i<2;++i)
        if(slots[i]>=0&&ids[i]>=0)
            loops[i]=heap.Read<int32_t>(src+size_t(slots[i])*0xa8)==ids[i]?
                SlotLoops(heap,src,slots[i]):AssetLoops(rt,heap,heap.Read<uintptr_t>(sc+0x10),ids[i]);
    active.clips.push_back({now,ids,slots,loops});
    while(active.clips.size()>40)active.clips.pop_front();
    const auto desired=now-(following?kFollowDelay:std::chrono::milliseconds(0));
    if(active.clips.front().at>desired)return;
    while(active.clips.size()>1&&active.clips[1].at<=desired)active.clips.pop_front();
    const auto& sample=active.clips.front();
    // Prefer actual commands, and only use the polling fallback after a gap.
    if(active.lastReplay!=Clock::time_point{}&&now-active.lastReplay<std::chrono::milliseconds(400))return;
    const auto actual=player_reader::ReadAnimationIds(dc,heap.base,heap.size,read);
    const auto vt=heap.Read<uintptr_t>(dc);
    uintptr_t play=0;
    if(InRange(rt.main.base(),rt.main.size(),vt,0x48))
        memcpy(&play,reinterpret_cast<const void*>(vt+0x40),8);
    for(int i=1;i>=0;--i){
        const int id=sample.ids[i],slot=sample.layers[i];
        if(active.lastClip[i]!=id||active.lastClipLayer[i]!=slot){
            active.lastClip[i]=-1;active.lastClipLayer[i]=-1;
        }
        if(id<0||slot<0||slot>28)continue;
        // A matching requested/behavior ID is not proof of a resolved clip.
        const auto track=ProbeTrack(heap,dc);
        if(actual[i]==id || (i==1&&track.id==id))continue;
        const auto record=dst+size_t(slot)*0xa8;
        if(heap.Read<int32_t>(record)==id &&
           (heap.Read<uint8_t>(record+0xa1)!=0 || track.id==id))continue;
        if(active.lastClip[i]==id&&active.lastClipLayer[i]==slot&&
           (!sample.loops[i]||now-active.lastClipAttempt[i]<std::chrono::milliseconds(600)))continue;
        active.lastClip[i]=id;active.lastClipLayer[i]=slot;active.lastClipAttempt[i]=now;
        if(!Call<int>(rt,kAnimationKeyValid,dp,id)){++resourceRejected;++animationSkipped;continue;}
        // Prefer component wrapper when the native vtable matches, otherwise
        // use the same validated native slot routine as the captured events.
        auto apply=[&](int s){
            const int loop=sample.loops[i];
            return play==rt.main.Addr(kComponentPlay)?Call<uint64_t>(rt,kComponentPlay,dc,id,s,loop,0,0.1f):
                Call<uint64_t>(rt,kNativePlay,dst,id,s,loop,0,0.1f,0.f);
        };
        if(!ownsDestination())return;
        const auto handle=apply(slot);
        if(uint32_t(handle>>32)>28){++animationSkipped;continue;}
        if(!ownsDestination())return;
        if(i==1&&slot==0)apply(14);
        if(!ownsDestination())return;
        const auto targetController=Controller(heap,entity);
        // Record only the handle returned by the target's native play routine.
        if(targetController&&heap.Read<uintptr_t>(targetController+8)==dc)
            Write(targetController+0x70+i*8,handle);
        ++animationReplayed;
        LOGI("PlayerMimic","animation fallback id=%d slot=%d targetBefore=%d handle=%llx",id,slot,actual[i],static_cast<unsigned long long>(handle));
    }
}


void EnsureAnimationUpdate(const Runtime& rt,const Heap& heap,uintptr_t local,uintptr_t entity,LocalState& active,Clock::time_point spawned,Clock::time_point now){
    if(!updateHook.load()||now<active.nextManual||!IsolatedAnimation(rt,heap,local,entity))return;
    const auto sc=Component(heap,local),dc=Component(heap,entity);
    const auto ss=Slots(heap,sc),ds=Slots(heap,dc);
    if(!ss||!ds||ss==ds||sc==dc||!SlotPool(heap,ds))return;
    if(!heap.Contains(dc,0x1a0))return;
    const auto vt=heap.Read<uintptr_t>(dc);
    if(!InRange(rt.main.base(),rt.main.size(),vt,0x100))return;
    uintptr_t update=0,play=0;
    memcpy(&update,reinterpret_cast<const void*>(vt+0xf8),8);
    memcpy(&play,reinterpret_cast<const void*>(vt+0x40),8);
    if(update!=rt.main.Addr(kUpdateComponent)||play!=rt.main.Addr(kComponentPlay))return;
    const auto pool=heap.Read<uintptr_t>(dc+0x10),sourcePool=heap.Read<uintptr_t>(sc+0x10);
    const auto manager=heap.Read<uintptr_t>(ds+0x1310);
    if(!heap.Contains(pool,0xb4)||pool==sourcePool||!heap.Contains(manager,0x38)||
       manager==heap.Read<uintptr_t>(ss+0x1310)||
       !heap.Contains(heap.Read<uintptr_t>(pool+0x18),8)||
       !heap.Contains(heap.Read<uintptr_t>(pool+0x20),0x48))return;
    const auto stamp=TickStamp(),lt=lastLocalTick.load(),mt=lastMimicTick.load();
    const float step=nativeStep.load();
    if(lt<=0||stamp-lt>100||!network_animation::UsableGraphStep(step)||
       now-spawned<std::chrono::seconds(2))return;
    // A previously observed native consumer can stall after a graph transition.
    // Use the same per-source-tick watchdog as online, including special slots.
    const auto sourceTick=localTicks.load();
    if(!network_animation::NeedsManualTick(stamp,mt,mimicTickIntervalMs.load(),
        sourceTick,active.lastManualSourceTick))return;
    std::array<int32_t,29> requestedSlots{};
    for(int slot=0;slot<29;++slot)
        requestedSlots[size_t(slot)]=heap.Read<int32_t>(ds+size_t(slot)*0xa8);
    bool animationWork=network_animation::HasRequestedAnimation(requestedSlots);
    if(!animationWork){
        // A native one-shot can clear its requested key before its resolved
        // timeline has finished. Keep advancing that exact active graph so
        // its terminal transition/blend can complete instead of freezing.
        for(int slot=0;slot<29;++slot){
            const auto track=ReadTimeline(heap,dc,slot);
            if(track.id>=0&&track.state>=0&&track.state<3){
                animationWork=true;break;
            }
        }
    }
    if(!animationWork)return;
    active.lastManualSourceTick=sourceTick;
    active.nextManual=now+std::chrono::milliseconds(16);
    if(manualTicks.load()==0)LOGI("PlayerMimic","animation component fallback begin step=%f",step);
    // Prevent the callsite probe from classifying our explicit tick as native.
    updateMimicSlots.store(0,std::memory_order_release);
    Call(rt,kUpdateComponent,dc,step);
    updateMimicSlots.store(ds,std::memory_order_release);
    ++manualTicks;
    if(manualTicks.load()==1)LOGI("PlayerMimic","animation component fallback completed");
}
void ReconcileTimeline(const Heap& heap,uintptr_t local,uintptr_t dc,uintptr_t ds,
                       size_t index,RemoteState& n,const NetState& v,int layer,
                       Clock::time_point now,Clock::time_point sampled){
    const int base=layer==0?113:118,idWord=layer==0?108:111;
    const int slot=v[idWord+1];
    auto& prev=n.phase[layer];
    // Never change a trigger clock or a track whose controller is not owned.
    if(hasInstance.load()||v[base]<0||v[idWord]<0||v[base+2]<=0||v[base+4]<=0||
       !(v[base+3]&1)||v[base+3]/2>=3||slot<0||slot>28||
       !n.layerLoop[layer]||n.layerSlot[layer]!=slot||
       n.clips[slot]<0||remoteWanted[index][slot].load()!=n.clips[slot]||
       heap.Read<int32_t>(ds+size_t(slot)*0xa8)!=n.clips[slot]){prev={};return;}
    const auto t=ReadTimeline(heap,dc,slot);
    if(t.id!=v[idWord]||!t.clock||t.token<0||t.state<0||t.state>=3||!t.loop||
       !std::isfinite(t.time)||!std::isfinite(t.duration)||t.time<0.f||t.duration<=0.f||
       heap.Read<uint8_t>(ds+size_t(slot)*0xa8+0xa1)||
       std::abs(v[base+1]/1000.f-t.duration)>.025f){prev={};return;}
    const float elapsed=std::chrono::duration<float>(now-sampled).count();
    // Drive rate recovery from the render/game frame, not packet arrivals.
    // The last valid remote rate can be reused across network jitter, but
    // stale samples must never accelerate a different or retired request.
    const float sourceRate=v[base+2]/1000.f;
    if(elapsed<0.f||elapsed>.60f||!std::isfinite(sourceRate)||sourceRate<=.05f||sourceRate>4.f){
        prev={};return;
    }
    const float dt=std::chrono::duration<float>(now-prev.at).count();
    const bool sameClock=prev.sourceToken==v[base+4]&&prev.trackToken==t.token;
    const auto observation=network_animation::ObserveLoopProgress(sameClock,
        prev.time,t.time,t.duration,sourceRate,dt,prev.slowSamples);
    if(observation.skip)return;
    prev={v[base+4],t.token,t.time,observation.slowSamples,now};
    if(observation.slowSamples<2)return;
    // Replace only the measured missing progression. Do not chase absolute
    // network phase (ambiguous after wrap), restart clips or rewind clocks.
    // Bound the correction to a single frame of source playback.
    const float next=network_animation::MissingLoopProgress(t.time,t.duration,sourceRate,observation.measuredRate,dt);
    if(next<=t.time)return;
    // Paired body tracks may refer to a single native clock.
    if(layer==1&&n.layerLoop[0]&&n.layerSlot[0]>=0&&
       ReadTimeline(heap,dc,n.layerSlot[0]).clock==t.clock)return;
    // Require independent pools and clocks, including other P2P actors.
    const auto aliases=[&](uintptr_t component){
        if(!component)return false;
        if(component==dc||heap.Read<uintptr_t>(component+0x10)==heap.Read<uintptr_t>(dc+0x10))return true;
        if(!Slots(heap,component))return false;
        for(int k=0;k<29;++k){const auto q=ReadTimeline(heap,component,k);if(q.clock&&q.clock==t.clock)return true;}
        return false;
    };
    if(aliases(Component(heap,local)))return;
    for(size_t other=0;other<kNetPeers;++other)
        if(other!=index&&aliases(remoteComponents[other].load()))return;
    // Re-check after the alias scan: a native tick may recycle the track
    // or advance the clock between observations. Never overwrite that tick.
    if(Slots(heap,dc)!=ds||heap.Read<uint8_t>(ds+size_t(slot)*0xa8+0xa1))return;
    const auto current=ReadTimeline(heap,dc,slot);
    if(current.id!=t.id||current.token!=t.token||current.clock!=t.clock||current.entry!=t.entry||
       !current.loop||current.state<0||current.state>=3||
       !std::isfinite(current.time)||std::abs(current.time-t.time)>.001f||next<=current.time||
       !heap.Contains(t.clock,0x18))return;
    Write(t.clock+0x14,next);prev.time=next;++netPhaseCorrections;
}
} // namespace
void ResetLocalHistory(LocalState& state,bool full){
    state.clips.clear();state.lastClip.fill(-1);
    if(full){state.defenseRequest.fill(-1);state.defenseToken.fill(-1);state.defenseLoop.fill(false);state.defenseRetry={};state.localPairVisual={};state.lastUnpairedToken=-1;state.lastManualSourceTick=0;state.lastEvents.fill({});state.lastReplay={};state.lastCommands.fill(std::nullopt);state.attackTrackId.fill(-1);state.attackTrackToken.fill(-1);}
}
// Capture only the local player's observed native requests after the user
// explicitly labels a stationary guard or parry demonstration.
void SampleOfflineDefense(const Heap& heap,uintptr_t local,DefenseSet& destination,
                          std::array<DefenseKey,2>& baseline,bool& initialized){
    const auto component=Component(heap,local), slots=Slots(heap,component);
    if(!slots||!SlotPool(heap,slots))return;
    std::array<DefenseKey,2> current{};
    for(size_t i=0;i<2;++i){
        const int slot=i==0?0:14;
        const auto t=ReadTimeline(heap,component,slot);
        const int key=heap.Read<int32_t>(slots+size_t(slot)*0xa8);
        if(!initialized||(t.id>=0&&t.state>=0&&t.state<3&&t.token>=0))
            current[i]={slot,key};
    }
    if(!initialized){baseline=current;initialized=true;return;}
    for(size_t i=0;i<2;++i)
        if(current[i].Valid()&&!(current[i]==baseline[i]))destination.Add(current[i]);
}

void ReplayLocalDefense(const Runtime& rt,const Heap& heap,uintptr_t local,uintptr_t entity,
                        LocalState& state,const DefenseCatalog& catalog,Clock::time_point now){
    if(!IsolatedAnimation(rt,heap,local,entity))return;
    const auto sc=Component(heap,local),dc=Component(heap,entity);
    const auto src=Slots(heap,sc),dst=Slots(heap,dc),pool=SlotPool(heap,dst);
    if(!src||!dst||src==dst||!pool)return;
    const auto owned=[&](){return IsolatedAnimation(rt,heap,local,entity)&&
        Component(heap,local)==sc&&Component(heap,entity)==dc&&
        Slots(heap,sc)==src&&Slots(heap,dc)==dst&&SlotPool(heap,dst)==pool;};
    for(size_t i=0;i<2;++i){
        const int slot=i==0?0:14;
        const auto record=dst+size_t(slot)*0xa8;
        const int key=heap.Read<int32_t>(src+size_t(slot)*0xa8);
        const auto t=ReadTimeline(heap,sc,slot);
        const bool live=t.id>=0&&t.token>=0&&t.state>=0&&t.state<3;
        if(!live||!catalog.Contains({slot,key})){
            // Release only a loop that this path actually submitted, and only
            // while the destination still contains that exact request.
            if(state.defenseLoop[i]&&state.defenseRequest[i]>=0&&
               heap.Read<int32_t>(record)==state.defenseRequest[i]&&SlotLoops(heap,dst,slot)&&owned())
                Call<uint64_t>(rt,kNativePlay,dst,-1,slot,0,0,0.f,0.f);
            state.defenseRequest[i]=-1;state.defenseToken[i]=-1;state.defenseLoop[i]=false;
            continue;
        }
        const bool loop=SlotLoops(heap,src,slot);
        if(state.defenseRequest[i]==key&&state.defenseToken[i]==t.token)continue;
        if(now<state.defenseRetry[i])continue;
        // One-shots must be observed near entry. Never restart a late clip.
        if(!loop&&(t.time<0.f||t.time>.45f))continue;
        if(!Call<int>(rt,kAnimationKeyValid,pool,key)||!owned())continue;
        const auto current=ReadTimeline(heap,dc,slot);
        if(heap.Read<int32_t>(record)==key&&current.id>=0&&current.state>=0&&current.state<3&&current.loop==loop){
            state.defenseRequest[i]=key;state.defenseToken[i]=t.token;state.defenseLoop[i]=loop;
            continue;
        }
        const auto handle=Call<uint64_t>(rt,kNativePlay,dst,key,slot,int(loop),0,.1f,0.f);
        if(uint32_t(handle>>32)>28){state.defenseRetry[i]=now+std::chrono::milliseconds(150);continue;}
        state.defenseRequest[i]=key;state.defenseToken[i]=t.token;state.defenseLoop[i]=loop;
        ++animationReplayed;
    }
}
void ReplayLocalAttacks(const Runtime& rt,const Heap& heap,uintptr_t local,uintptr_t entity,LocalState& state,Clock::time_point spawned,Clock::time_point now,const DefenseCatalog* reserved){
    ReplayAnimations(rt,heap,local,entity,state,false,now,reserved);
    EnsureAnimationUpdate(rt,heap,local,entity,state,spawned,now);
}
void TickLocalPassive(const Runtime& rt,const Heap& heap,uintptr_t local,uintptr_t entity,LocalState& state,Clock::time_point spawned,Clock::time_point now){
    if(IsolatedAnimation(rt,heap,local,entity))updateMimicSlots.store(Slots(heap,Component(heap,entity)));
    EnsureAnimationUpdate(rt,heap,local,entity,state,spawned,now);
}
void TickLocalClips(const Runtime& rt,const Heap& heap,uintptr_t local,uintptr_t entity,LocalState& state,bool following,Clock::time_point now){
    if(now>=state.nextAnim){state.nextAnim=now+std::chrono::milliseconds(50);MirrorClips(rt,heap,local,entity,state,following,now);}
}
void SuspendRemote(size_t index){remoteNativeLoopGrant[index]=0;remoteLease[index]=0;remoteProtected[index]=0;remoteActionMask[index]=0;}
void DetachRemote(size_t index){remoteNativeLoopGrant[index]=0;death::ClearDeath(int(index));remoteLease[index]=0;remoteActionMask[index]=0;remoteProtected[index]=0;remoteSlots[index]=0;remoteComponents[index]=0;remoteTicks[index]=0;remoteManualTicks[index]=0;remoteTickIntervalMs[index]=0;remoteLastTick[index]=0;}
RemoteState PreserveOnRetirement(const RemoteState& previous){RemoteState state;state.triggers=previous.triggers;return state;}
void StartRemote(size_t index,RemoteState& state,bool generationChanged){
    death::ClearDeath(int(index));
    if(generationChanged){state.triggers={};remoteTriggerIds[index].Clear();}
    state.clips.fill(-1);state.failedClip.fill(-1);state.clipRetry={};
}
namespace {
// Only network-writer bookkeeping is discarded; source token watermarks
// survive lease gaps and passive/native ownership, so old rolls cannot replay.
void ResetRemotePlayback(size_t index,RemoteState& n,bool sameGraph){
    SuspendRemote(index);
    for(auto& wanted:remoteWanted[index])wanted=-1;
    auto clean=PreserveOnRetirement(n);
    clean.clips.fill(-1);clean.failedClip.fill(-1);
    if(sameGraph){
        clean.lastManualSourceTick=n.lastManualSourceTick;
        clean.recipientEchoes=n.recipientEchoes;
    }
    n=std::move(clean);
}
struct RemoteGraph {uintptr_t sc=0,dc=0,ss=0,ds=0,dp=0;explicit operator bool()const{return ds!=0;}};
RemoteGraph BindRemoteGraph(const Runtime& rt,const Heap& heap,uintptr_t local,uintptr_t entity,size_t index,RemoteState& n){
    if(!IsolatedAnimation(rt,heap,local,entity)){SuspendRemote(index);++netAnimUnavailable;return {};}
    auto sc=Component(heap,local),dc=Component(heap,entity);
    auto ss=Slots(heap,sc),ds=Slots(heap,dc),dp=SlotPool(heap,ds);
    if(!ss||!ds||ss==ds||!dp||sc==dc){SuspendRemote(index);++netAnimUnavailable;return {};}
    if(ds==updateMimicSlots.load()){SuspendRemote(index);++netAnimUnavailable;return {};}
    for(size_t other=0;other<kNetPeers;++other)if(other!=index&&ds==remoteSlots[other].load()){SuspendRemote(index);++netAnimUnavailable;return {};}
    if(remoteSlots[index].load()!=ds||remoteComponents[index].load()!=dc){
        ResetRemotePlayback(index,n,false);
        remoteTicks[index]=0;remoteManualTicks[index]=0;remoteTickIntervalMs[index]=0;remoteLastTick[index]=0;
        remoteComponents[index]=dc;
        remoteSlots[index]=ds;
    }
    return {sc,dc,ss,ds,dp};
}
bool AdvanceRemoteGraph(const Runtime& rt,const Heap& heap,uintptr_t local,uintptr_t entity,
                        Clock::time_point spawned,size_t index,RemoteState& n,RemoteGraph graph,Clock::time_point now){
    const auto sc=graph.sc,dc=graph.dc,ss=graph.ss,ds=graph.ds;
    const auto stamp=TickStamp(),lastTick=remoteLastTick[index].load();
    const auto sourceTick=localTicks.load(),lastManualSourceTick=n.lastManualSourceTick;
    const int observedNativeInterval=remoteTickIntervalMs[index].load(std::memory_order_acquire);
    const auto intervalMs=observedNativeInterval;
    auto lt=lastLocalTick.load();
    float step=nativeStep.load();
    const auto report=[&](RemoteGraphDecision reason){
        RecordRemoteGraphDecision(index,reason,stamp,lastTick,lt,intervalMs,
            sourceTick,lastManualSourceTick,step,now);
    };
    if(!IsolatedAnimation(rt,heap,local,entity)||Component(heap,entity)!=dc||
       Slots(heap,dc)!=ds){
        SuspendRemote(index);++netAnimUnavailable;report(RemoteGraphDecision::GraphInvalid);return false;
    }
    if(!updateHook.load()){report(RemoteGraphDecision::HookUnavailable);return false;}
    if(now-spawned<std::chrono::milliseconds(500)){report(RemoteGraphDecision::SpawnGrace);return false;}
    switch(network_animation::ManualTickGate(stamp,lastTick,intervalMs,sourceTick,lastManualSourceTick)){
        case network_animation::ManualTickReadiness::NoSourceTick:
            report(RemoteGraphDecision::NoSourceTick);return false;
        case network_animation::ManualTickReadiness::SourceTickAlreadyUsed:
            report(RemoteGraphDecision::SourceTickAlreadyUsed);return false;
        case network_animation::ManualTickReadiness::NativeTickRecent:
            report(RemoteGraphDecision::NativeTickRecent);return false;
        case network_animation::ManualTickReadiness::Ready:
            break;
    }
    auto vt=heap.Read<uintptr_t>(dc);
    if(!heap.Contains(dc,0x1a0)||!InRange(rt.main.base(),rt.main.size(),vt,0x100)){
        report(RemoteGraphDecision::ControllerInvalid);return false;
    }
    uintptr_t update=0,play=0;
    memcpy(&update,reinterpret_cast<const void*>(vt+0xf8),8);
    memcpy(&play,reinterpret_cast<const void*>(vt+0x40),8);
    if(update!=rt.main.Addr(kUpdateComponent)||play!=rt.main.Addr(kComponentPlay)){
        report(RemoteGraphDecision::VTableMismatch);return false;
    }
    auto pool=heap.Read<uintptr_t>(dc+0x10),mgr=heap.Read<uintptr_t>(ds+0x1310);
    if(!heap.Contains(pool,0xb4)||pool==heap.Read<uintptr_t>(sc+0x10)||!heap.Contains(mgr,0x38)||
        mgr==heap.Read<uintptr_t>(ss+0x1310)||!heap.Contains(heap.Read<uintptr_t>(pool+0x18),8)||
        !heap.Contains(heap.Read<uintptr_t>(pool+0x20),0x48)){
        report(RemoteGraphDecision::PoolInvalid);return false;
    }
    lt=lastLocalTick.load();step=nativeStep.load();
    if(lt<=0||stamp-lt>100){report(RemoteGraphDecision::LocalTickStale);return false;}
    if(!network_animation::UsableGraphStep(step)){report(RemoteGraphDecision::InvalidStep);return false;}
    n.lastManualSourceTick=sourceTick;
    struct RemoteManualScope {
        const uintptr_t previous=remoteManualSlots;
        explicit RemoteManualScope(uintptr_t target){remoteManualSlots=target;}
        ~RemoteManualScope(){remoteManualSlots=previous;}
    };
    {
        RemoteManualScope manualScope(ds);
        Call(rt,kUpdateComponent,dc,step);
    }
    ++netManualUpdates;
    report(RemoteGraphDecision::ManualUpdate);
    return true;
}
std::atomic<unsigned> passiveGraphTicks{0},nativeVisualMissing{0},nativeVisualSubmitted{0},nativeVisualRecovered{0},nativeVisualRejected{0};
std::atomic<unsigned> richPlayed{0},richRecovered{0},bodyPairRepairs{0},bodyPairRepairFailed{0};
std::atomic<unsigned> strandedPoseReleases{0},leaseReclaims{0},recipientEchoesRetired{0};
int64_t AnimationStamp(Clock::time_point at){
    return std::chrono::duration_cast<std::chrono::milliseconds>(at.time_since_epoch()).count();
}
void RetireRecipientEchoes(size_t index,RemoteState& n,NetState& snapshot,Clock::time_point sampled,Clock::time_point now){
    pair_clip::FilterRecipientEchoes(n.recipientEchoes,snapshot,AnimationStamp(sampled),AnimationStamp(now),
        [&](int layer,int id,int token){
            auto& ledger=n.triggers[layer];
            if(!ledger.Seen(token))++recipientEchoesRetired;
            ledger.Consume(token);
            remoteTriggerIds[index].Remember(id);
        });
}
bool NativeRecipientPresentation(const Heap& heap,uintptr_t entity,const RemoteState& n,int64_t now){
    for(const auto& echo:n.recipientEchoes){
        if(echo.id<0||!pair_clip::Fresh(now-echo.observedAt,3500))continue;
        const auto a=pair_clip::ExactTrack(heap,entity,echo.id,28);
        const auto b=pair_clip::ExactTrack(heap,entity,echo.id,12);
        if(echo.Owns(a.token,b.token,now))return true;
    }
    return false;
}
}
void TickPassiveRemote(const Runtime& rt,const Heap& heap,uintptr_t local,uintptr_t entity,
                       Clock::time_point spawned,size_t index,RemoteState& n,const NetState& rawSnapshot,
                       Clock::time_point sampled,Clock::time_point now){
    // Yield animation choice, NOT animation processing. This path never
    // mirrors remote locomotion, changes the local actor or moves the replica.
    SuspendRemote(index);
    const auto graph=BindRemoteGraph(rt,heap,local,entity,index,n);
    if(!graph)return; // local recipient recovery is owned exclusively by TickNetwork
    if(now>=remoteAnimationProbeNext[index]){
        remoteAnimationProbeNext[index]=now+std::chrono::milliseconds(250);
        const auto age=std::chrono::duration_cast<std::chrono::milliseconds>(now-sampled).count();
        RecordRemoteAnimationProbe(heap,entity,graph.dc,index,n,rawSnapshot,age,
            remoteActionMask[index].load(),now,true);
    }
    if(!n.passiveOwnership){
        // Native paired playback may replace a request with the same ID.
        // Discard stale writer ownership, but never reset source token ledgers.
        ResetRemotePlayback(index,n,true);
        n.passiveOwnership=true;
    }
    n.nextAnim={};n.lastAnimSample={};
    NetState echoSnapshot=rawSnapshot;
    RetireRecipientEchoes(index,n,echoSnapshot,sampled,now);
    if(AdvanceRemoteGraph(rt,heap,local,entity,spawned,index,n,graph,now))++passiveGraphTicks;
    const auto pair=native_pair::Read(rt,heap,local,entity);
    const auto stamp=TickStamp();
    if(!pair||!pair_clip::ActiveFromInitiator(pair.Evidence())||pair.param>0x7fffffffu){n.nativeVisual={};return;}
    auto& repair=n.nativeVisual;
    const auto sourceNode=native_pair::ReadNode(heap,local);
    if(!sourceNode.address||sourceNode.param!=pair.param)return;
    const auto base=pair_clip::ReadPlan(rt,heap,int32_t(pair.param),sourceNode.parameter);
    if(!base.Valid())return;
    // Observe the recipient independently: the initiator's clock can
    // already have advanced to the next phase while this one is live.
    const auto recipient=pair_clip::CapturePairedTrack(heap,entity,base,pair.remoteState,28);
    if(recipient.phase>=0&&recipient.track.token>=0){
        const auto a=pair_clip::ExactTrack(heap,entity,recipient.track.id,28);
        const auto b=pair_clip::ExactTrack(heap,entity,recipient.track.id,12);
        n.recipientEchoes[recipient.phase].Observe(recipient.track.id,a.token,b.token,
            int(std::round(recipient.track.time*1000.f)),AnimationStamp(now));
        RetireRecipientEchoes(index,n,echoSnapshot,sampled,now);
    }
    const auto observed=pair_clip::CapturePairedTrack(heap,local,base,pair.localState,28);
    if(observed.phase<0||observed.track.token<0)return;
    const auto plan=pair_clip::PhasePlan(base,observed.phase);
    if(!plan.Valid()||!repair.ObservePhase(int32_t(pair.param),observed.phase,stamp))return;
    const auto slots=pair_clip::InspectEntrySlots(heap,graph.dc,plan.recipient);
    if(slots.active){
        if(repair.MarkObserved()&&repair.submitted)++nativeVisualRecovered;
        return;
    }
    // Missing playback can be a pending native request, not a missing
    // animation. Give the original consumer priority and never restart
    // an observed or completed matching instance.
    const auto& source=observed.track;
    if(!repair.Ready(stamp,source.time,slots.pending,slots.occupied,slots.matching))return;
    repair.attempted=true;++nativeVisualMissing;
    const auto accepted=pair_clip::RestoreReplicaEntry(rt,heap,local,entity,int32_t(pair.param),plan.recipient,graph.dc,graph.ds);
    repair.submitted=accepted>0;
    if(accepted)++nativeVisualSubmitted;
    else ++nativeVisualRejected;
}
std::string PassiveGraphStatus(){
    std::string out="\nNative pair visual · passive ticks "+std::to_string(passiveGraphTicks.load())+
        " · missing entry "+std::to_string(nativeVisualMissing.load())+
        " · requests accepted "+std::to_string(nativeVisualSubmitted.load())+
        " · observed recovery "+std::to_string(nativeVisualRecovered.load())+
        " · rejected "+std::to_string(nativeVisualRejected.load())+
        " · recipient echoes retired "+std::to_string(recipientEchoesRetired.load())+
        "\nMimic actions · parâmetros "+std::to_string(richPlayed.load())+" · relógios recuperados "+std::to_string(richRecovered.load())+" · reanexados "+std::to_string(netTriggerReattached.load())+" · pares reparados "+std::to_string(bodyPairRepairs.load())+" · pares recusados "+std::to_string(bodyPairRepairFailed.load())+
        "\nMimic handoff · poses órfãs "+std::to_string(strandedPoseReleases.load())+
        " · leases recuperadas "+std::to_string(leaseReclaims.load());
    bool reported=false;
    const auto now=Clock::now();
    const auto label=[](int value){return value>=0?std::to_string(value):std::string("-");
    };
    std::lock_guard lock(remoteAnimationProbeMutex);
    for(size_t peer=0;peer<remoteAnimationProbes.size();++peer){
        const auto& probe=remoteAnimationProbes[peer];
        if(!probe.valid||now-probe.updated>std::chrono::seconds(3))continue;
        reported=true;
        out+="\nEnhanced animation sync · peer "+std::to_string(peer)+
            " · selection owner "+std::string(probe_policy::SelectionOwnerName(
                static_cast<probe_policy::SelectionOwner>(probe.selectionOwner)))+
            " · passive "+(probe.passive?std::string("yes"):std::string("no"))+
            " · controller "+(probe.controllerBound?std::string("bound"):std::string("unbound"))+
            " · snapshot age "+std::to_string(probe.ageMs)+" ms"+
            " · masks action="+std::to_string(probe.actionMask)+
            " protected="+std::to_string(probe.protectedMask)+
            " · consumer native="+std::to_string(probe.nativeConsumeTicks)+
            " (+"+std::to_string(probe.nativeConsumeDelta)+") manual="+
            std::to_string(probe.manualConsumeTicks)+" (+"+
            std::to_string(probe.manualConsumeDelta)+")";
        for(size_t layer=0;layer<2;++layer){
            out+=layer==0?" · lower [":" · upper [";
            out+="source="+label(probe.sourceId[layer])+"/"+label(probe.sourceSlot[layer])+
                " request="+label(probe.sourceRequest[layer])+
                " · sourceRate="+(probe.sourceRateMilli[layer]>=0?
                    std::to_string(probe.sourceRateMilli[layer]/1000.f):std::string("-"))+
                " token="+label(probe.sourceToken[layer])+" phaseSlow="+label(probe.phaseSlowSamples[layer])+
                " · owner="+label(probe.layerId[layer])+"/"+label(probe.layerSlot[layer])+
                " · writer="+label(probe.writerClip[layer])+
                " · track="+label(probe.trackId[layer])+" token="+label(probe.trackToken[layer])+
                " state="+label(probe.trackState[layer])+" time="+label(probe.trackTimeMs[layer])+
                "ms loop="+label(probe.trackLoop[layer])+
                " · pose-path="+std::string(probe_policy::PosePipelineStatusName(
                    static_cast<probe_policy::PosePipelineStatus>(probe.posePipelineStatus[layer])))+
                " · trigger="+label(probe.triggerId[layer])+"/"+label(probe.triggerRequested[layer])+
                " deadline="+label(probe.triggerRemainingMs[layer])+"ms layer="+label(probe.triggerSourceLayer[layer])+
                " phase-align="+label(probe.triggerSourceToken[layer])+"/"+
                    label(probe.phaseAlignedSourceToken[layer])+"@"+label(probe.phaseAlignedTrackToken[layer])+
                " handoff="+(probe.triggerSourceHandoffConfirmed[layer]?std::string("yes"):std::string("no"))+
                " progress="+label(probe.triggerProgressAgeMs[layer])+"ms"+
                " sample="+label(probe.triggerProgressSampleAgeMs[layer])+"ms"+
                " token="+label(probe.triggerProgressToken[layer])+
                (probe.triggerProgressStalled[layer]?std::string(" STALLED"):std::string(""))+
                " · handle="+label(probe.handleId[layer])+"/"+label(probe.handleSlot[layer])+
                " bind="+std::string(probe_policy::HandleBindingName(
                    static_cast<probe_policy::HandleBinding>(probe.handleBinding[layer])))+
                " request="+label(probe.handleRequest[layer])+
                " track="+label(probe.handleTrackId[layer])+" token="+label(probe.handleTrackToken[layer])+
                " state="+label(probe.handleTrackState[layer])+
                " time="+label(probe.handleTrackTimeMs[layer])+"ms"+
                " clock="+std::string(probe_policy::TrackClockStatusName(
                    static_cast<probe_policy::TrackClockStatus>(probe.handleClockStatus[layer])))+
                ((probe.handleClockStatus[layer]>=int(probe_policy::TrackClockStatus::Advancing)&&
                  probe.handleClockWindowMs[layer]>0)?
                    std::string(" (")+(probe.handleClockDeltaMs[layer]>=0?"+":"")+
                    std::to_string(probe.handleClockDeltaMs[layer])+"/"+
                    std::to_string(probe.handleClockWindowMs[layer])+"ms)":
                    std::string(""))+"]";
        }
        if(probe.graphUpdated!=Clock::time_point{}&&now-probe.graphUpdated<=std::chrono::seconds(3)){
            out+=" · graph="+std::string(RemoteGraphDecisionName(probe.graphDecision))+
                " native="+label(probe.nativeTickAgeMs)+"ms local="+label(probe.localTickAgeMs)+"ms"+
                " source="+std::to_string(probe.graphSourceTick)+"/"+std::to_string(probe.graphLastManualSourceTick)+
                " interval="+label(probe.graphIntervalMs)+"ms step="+label(probe.graphStepMilli)+"ms";
        }
    }
    if(!reported)out+="\nEnhanced animation sync · aguardando amostra remota";
    return out;
}
void TickRemote(const Runtime& rt,const Heap& heap,uintptr_t local,uintptr_t entity,Clock::time_point spawned,size_t index,RemoteState& n,const NetState& rawSnapshot,const NetHints& hints,const network_animation::ActionBatch& actions,Clock::time_point sampled,Clock::time_point now){
    // A native interaction can begin after the frame-level ownership check.
    // Recheck before granting the ordinary network writer a new lease.
    if(native_pair::Read(rt,heap,local,entity)||pair_clip::EntityPresentationOwned(rt,heap,entity)){
        TickPassiveRemote(rt,heap,local,entity,spawned,index,n,rawSnapshot,sampled,now);return;
    }
    const auto graph=BindRemoteGraph(rt,heap,local,entity,index,n);
    if(!graph)return;
    // Reciprocal nodes may retire before the actual recipient timeline.
    // Keep that confirmed presentation passive until its track releases.
    if(NativeRecipientPresentation(heap,entity,n,AnimationStamp(now))){
        TickPassiveRemote(rt,heap,local,entity,spawned,index,n,rawSnapshot,sampled,now);return;
    }
    n.passiveOwnership=false;n.nativeVisual={};
    using namespace network_animation;
    NetState snapshot=rawSnapshot;
    RetireRecipientEchoes(index,n,snapshot,sampled,now);
    const auto age=std::chrono::duration_cast<std::chrono::milliseconds>(now-sampled).count();
    // Diagnostics are independent from the movement presentation clock.
    // This captures source intent and destination graph state without writes.
    if(now>=remoteAnimationProbeNext[index]){
        remoteAnimationProbeNext[index]=now+std::chrono::milliseconds(250);
        RecordRemoteAnimationProbe(heap,entity,graph.dc,index,n,snapshot,age,
            remoteActionMask[index].load(),now,false);
    }
    // The native controller may have replaced any old request while our
    // lease was suspended, even if the graph pointer/clip ID did not change.
    // Drop only destination ownership once, not the received action ledger.
    if(n.ordinaryLeaseHeld&&remoteLease[index].load()<=TickStamp()){
        ResetRemotePlayback(index,n,true);++leaseReclaims;
    }
    if(PlaybackLeaseRemaining(age)<=0){
        if(n.ordinaryLeaseHeld){ResetRemotePlayback(index,n,true);++leaseReclaims;}
        else {n.nativeLoop.Cancel();SuspendRemote(index);}
        // Expired snapshots must not issue old animation commands, but the
        // isolated native component still needs frame updates so an in-flight
        // clip can reach its natural terminal state instead of freezing.
        AdvanceRemoteGraph(rt,heap,local,entity,spawned,index,n,graph,now);
        return;
    }
    const auto equip=heap.Read<uintptr_t>(entity+0x7d8);
    const int currentGrip=heap.Contains(equip,0x80)?heap.Read<int32_t>(equip+8):-1;
    std::array<ActionEvent,2> evidence{};
    // Journal evidence is scoped to the current raw action; never resurrect
    // a superseded clip or a confirmed loop/ended instance.
    if(snapshot[1]>0&&snapshot[57]>=0&&currentGrip==snapshot[57])for(size_t i=0;i<kActionEventCount;++i){
        const auto e=EventAt(actions,i);
        if(!MatchesRawAction(e,snapshot,currentGrip,age,ValidAction(e)&&ExplicitSlotRepeat(hints[0],e[Slot])))continue;
        const int l=e[Layer],iw=l==0?108:111,b=l==0?113:118;
        if(snapshot[b]>=0){
            if(!SameAction(e,l,snapshot[b+4],snapshot[iw],snapshot[iw+1],snapshot[8+e[Slot]],snapshot[57]))continue;
            if((snapshot[b+3]&1)||snapshot[b+3]/2>=3)continue;
        }else if((snapshot[iw]>=0&&(snapshot[iw]!=e[Clip]||snapshot[iw+1]!=e[Slot]))||n.triggers[l].Seen(e[Token]))continue;
        // Prefer the newest action instance across token wrap; age breaks ties only.
        const auto& old=evidence[l];
        const bool newer=ValidAction(old)&&e[Token]!=old[Token]&&
            (e[Token]>old[Token]?e[Token]-old[Token]<=0x3fffffff:old[Token]-e[Token]>0x3fffffff);
        if(!ValidAction(old)||newer||(e[Token]==old[Token]&&e[Age]<old[Age]))evidence[l]=e;
    }
    for(int l=0;l<2;++l){
        const auto& e=evidence[l];const int iw=l==0?108:111,b=l==0?113:118;
        if(ValidAction(e)&&snapshot[b]<0){
            snapshot[iw]=e[Clip];snapshot[iw+1]=e[Slot];snapshot[b]=e[Time]+e[Age];snapshot[b+1]=e[Duration];
            // Preserve a captured action rate for phase alignment. Older
            // journal entries use zero as "unknown", so retain the 1x fallback.
            snapshot[b+2]=e[Rate]>0?e[Rate]:-1;
            snapshot[b+3]=4;snapshot[b+4]=e[Token];++richRecovered;
        }
    }
    if(hints[0]<0&&snapshot[108]<0&&snapshot[111]<0&&snapshot[68]<0&&
       std::all_of(snapshot.begin()+8,snapshot.begin()+37,[](int x){return x<0;})){
        n.nativeLoop.Cancel();remoteNativeLoopGrant[index]=0;
        AdvanceRemoteGraph(rt,heap,local,entity,spawned,index,n,graph,now);return;
    }
    const auto sc=graph.sc,dc=graph.dc,ss=graph.ss,ds=graph.ds,dp=graph.dp;
    // Only the frame thread writes to the independently owned native slots.
    const auto submitClip=[&](int id,int slot,int layer,bool pair,bool loop,Clock::time_point deadline=Clock::time_point{}){
        // Native calls can replace a graph during this same frame. Do not
        // submit a clip through a cached component or slots table.
        if(!IsolatedAnimation(rt,heap,local,entity)||Component(heap,entity)!=dc||
           Slots(heap,dc)!=ds||SlotPool(heap,ds)!=dp){
            SuspendRemote(index);++netAnimUnavailable;return false;
        }
        if(id>=0&&!Call<int>(rt,kAnimationKeyValid,dp,id)){++netAnimRejected;return false;}
        // Identical live request: do not re-call native Play. 97388 dirties
        // blend/time and is the main source of stutter on bools.
        if(hybrid_animation::ReuseNativeRequest(loop,deadline!=Clock::time_point{})&&
           id>=0&&slot>=0&&slot<=28&&n.clips[slot]==id&&n.clipLoop[slot]==loop){
            const auto record=ds+size_t(slot)*0xa8;
            if(heap.Read<int32_t>(record)==id&&SlotLoops(heap,ds,slot)==loop){
                const auto track=ReadTimeline(heap,dc,slot);
                const int iw=slot==0?108:slot==14?111:-1;
                const bool identity=track.id==id||(iw>=0&&snapshot[iw+1]==slot&&
                    snapshot[8+slot]==id&&track.id==snapshot[iw]);
                const bool live=identity&&track.id>=0&&track.state>=0&&!TimelineEnded(track)&&track.loop==loop;
                const bool pending=heap.Read<uint8_t>(record+0xa1)!=0;
                if(live||pending){
                    remoteWanted[index][slot]=id;
                    if(deadline!=Clock::time_point{}){
                        n.playingTriggers[slot]={id,id,deadline};
                        n.playingTriggers[slot].sourceLayer=layer;
                    }else n.playingTriggers[slot]={};
                    if(layer>=0){
                        const auto ctl=Controller(heap,entity);
                        if(ctl&&heap.Read<uintptr_t>(ctl+8)==dc){
                            const uint64_t handle=uint64_t(uint32_t(id))|(uint64_t(uint32_t(slot))<<32);
                            if(heap.Read<uint64_t>(ctl+(layer==0?0x78:0x70))!=handle)
                                Write(ctl+(layer==0?0x78:0x70),handle);
                        }
                    }
                    return true;
                }
            }
        }
        uintptr_t wrapper=0;
        const auto vt=heap.Read<uintptr_t>(dc);
        if(InRange(rt.main.base(),rt.main.size(),vt,0x48))
            memcpy(&wrapper,reinterpret_cast<const void*>(vt+0x40),8);
        struct Guard{bool old=networkPlay;Guard(){networkPlay=true;}~Guard(){networkPlay=old;}} guard;
        auto command=[&](int s){
            if(!loop&&deadline!=Clock::time_point{}&&(s==0||s==14)){
                const auto& e=evidence[s==0?0:1];
                if(ValidAction(e)&&e[Clip]==id&&e[Request]==id&&e[Slot]==s&&e[Kind]&&n.failedTrigger[s==0?0:1]!=e[Token]&&n.pairRepair.id<0){
                    uint64_t rich=0;const float blend=float(e[Blend])*.001f,rate=float(e[Rate])*.001f;
                    if(e[Kind]==2)rich=Call<uint64_t>(rt,kNativePlaySimple,ds,id,s,0);
                    else if(e[Rate]==0&&wrapper==rt.main.Addr(kComponentPlay))rich=Call<uint64_t>(rt,kComponentPlay,dc,id,s,0,0,blend);
                    else rich=Call<uint64_t>(rt,kNativePlay,ds,id,s,0,0,blend,rate);
                    if(int32_t(rich)==id&&uint32_t(rich>>32)==uint32_t(s))++richPlayed;
                    // A refusal is retried by the existing ledger, never a
                    // second immediate native call to the same slot.
                    return rich;
                }
            }
            return id>=0&&wrapper==rt.main.Addr(kComponentPlay)?
                Call<uint64_t>(rt,kComponentPlay,dc,id,s,int(loop),0,0.1f):
                Call<uint64_t>(rt,kNativePlay,ds,id,s,int(loop),0,0.1f,0.f);
        };
        const auto recordSlot=[&](int s){
            n.clips[s]=id;n.clipLoop[s]=loop;n.loopWatch[s].Reset();remoteWanted[index][s]=id;
            n.playingTriggers[s]=deadline==Clock::time_point{}?RemoteState::PlayingTrigger{}:RemoteState::PlayingTrigger{id,id,deadline};
            if(deadline!=Clock::time_point{})n.playingTriggers[s].sourceLayer=layer;
        };
        auto handle=command(slot);
        if(uint32_t(handle>>32)>28||(id>=0&&uint32_t(handle>>32)!=uint32_t(slot))||int32_t(handle)!=id){++netAnimRejected;return false;}
        recordSlot(slot);
        if(layer>=0){
            const auto ctl=Controller(heap,entity);
            if(ctl&&heap.Read<uintptr_t>(ctl+8)==dc)Write(ctl+(layer==0?0x78:0x70),handle);
        }
        if(pair&&slot==0&&IsolatedAnimation(rt,heap,local,entity)&&Component(heap,entity)==dc&&Slots(heap,dc)==ds&&SlotPool(heap,ds)==dp){
            const auto upperRecord=ds+14*0xa8;
            const int previousUpperRequest=heap.Read<int32_t>(upperRecord);
            const bool previousUpperPending=heap.Read<uint8_t>(upperRecord+0xa1)!=0;
            const auto previousUpperTrack=ReadTimeline(heap,dc,14);
            auto paired=command(14);
            if(uint32_t(paired>>32)==14&&int32_t(paired)==id){
                n.pairRepair={};
                recordSlot(14);
                if(layer==0){
                    const auto ctl=Controller(heap,entity);
                    if(ctl&&heap.Read<uintptr_t>(ctl+8)==dc)Write(ctl+0x70,paired);
                }
            }else if(!loop&&deadline!=Clock::time_point{}&&OrdinaryAttack(id)&&snapshot[117]>0){
                n.pairRepair={id,snapshot[117],previousUpperRequest,previousUpperTrack.token,
                    previousUpperPending,std::min(deadline,now+std::chrono::milliseconds(250)),
                    now+std::chrono::milliseconds(80)};
            }
        }
        return true;
    };
    // A clip sampled at 30 Hz can hold its last discrete pose one frame
    // before duration. Widen the terminal tolerance only with a fresh
    // matching source ending or affirmative continuous handoff on its layer.
    const auto sourceHandoff=[&](int slot,const RemoteState::PlayingTrigger& claim){
        if(claim.sourceHandoffConfirmed)return true;
        if(!PlaybackCompletionEvidenceUsable(age)||claim.id<0)return false;
        for(int l=0;l<2;++l){
            const bool mirrored=l==0&&slot==14&&n.layerSlot[0]==0&&
                n.playingTriggers[0].id==claim.id&&n.playingTriggers[0].deadline==claim.deadline;
            if(claim.sourceLayer>=0?claim.sourceLayer!=l:(n.layerSlot[l]!=slot&&!mirrored))continue;
            const int iw=l==0?108:111,b=l==0?113:118,canonical=l==0?0:14;
            const bool timed=snapshot[b]>=0&&snapshot[b+3]>=0;
            const int selected=snapshot[iw+1];
            const int selectedRaw=selected>=0&&selected<=28?snapshot[8+selected]:-1;
            const int canonicalRaw=snapshot[8+canonical];
            const int repeatSlot=network_animation::SourceHandoffRepeatSlot(
                selected,canonical,selectedRaw,canonicalRaw,claim.requested,hints[0]);
            if(timed&&!(snapshot[b+3]&1)&&snapshot[iw]>=0){
                const bool sourceEnded=SourceTriggerEndedAt(
                    snapshot[b],snapshot[b+1],snapshot[b+3]/2,snapshot[b+2],age);
                if(snapshot[iw]==claim.id&&sourceEnded)return true;
                const bool sourceActionStillOwns=snapshot[iw]==claim.id?
                    !sourceEnded:SourceActionOpen(
                        snapshot[b],snapshot[b+1],snapshot[b+3]/2,snapshot[b+2],age);
                const int raw=repeatSlot>=0?snapshot[8+repeatSlot]:-1;
                if(SourceContinuousHandoff(claim.requested,raw,
                    repeatSlot>=0,sourceActionStillOwns))return true;
                continue; // a different still-open source action retains ownership
            }
            const bool canonicalRepeat=canonicalRaw>=0&&canonicalRaw!=claim.requested&&
                ExplicitSlotRepeat(hints[0],canonical);
            if((timed&&(snapshot[b+3]&1)&&snapshot[iw]>=0&&repeatSlot>=0)||
               (!timed&&canonicalRepeat))return true;
        }
        return false;
    };
    const auto alignTriggerPhase=[&](int slot,RemoteState::PlayingTrigger& action,
                                     const Timeline& track,bool matches,bool pending){
        if(action.sourceToken<0||track.token<0||
           (action.phaseAlignedSourceToken==action.sourceToken&&
            action.phaseAlignedTrackToken==track.token)||
           !matches||pending||track.id!=action.id||track.loop||track.state<0||track.state>=3||
           !track.clock||!network_animation::ActionSampleUsable(age))return;
        const int layer=action.sourceLayer;
        if(layer<0||layer>1)return;
        const int iw=layer==0?108:111,base=layer==0?113:118;
        if(snapshot[iw]!=action.id||snapshot[base+4]!=action.sourceToken||
           snapshot[base+3]<0||(snapshot[base+3]&1)||snapshot[base+3]/2>=3||
           !network_animation::SourceActionOpen(snapshot[base],snapshot[base+1],
               snapshot[base+3]/2,snapshot[base+2],age))return;
        const int64_t phaseMs=network_animation::TriggerPhaseAt(
            snapshot[base],snapshot[base+2],age);
        // The conservative replay-age gate may keep an old action eligible
        // at 1x. Phase seeking must still reject it when the captured rate
        // proves the source has already reached its terminal window.
        if(phaseMs<0||phaseMs>=int64_t(snapshot[base+1])-35)return;
        const float sourceDuration=float(snapshot[base+1])*.001f;
        if(!std::isfinite(sourceDuration)||sourceDuration<=.035f||
           !std::isfinite(track.duration)||track.duration<=.035f||track.duration>120.f||
           std::abs(track.duration-sourceDuration)>.075f||
           !std::isfinite(track.time)||track.time<0.f||
           !heap.Contains(track.clock,0x18)||Component(heap,entity)!=dc||Slots(heap,dc)!=ds)return;
        // Re-read the exact allocation immediately before touching its clock:
        // never seek a recycled track or an independently replaced clip.
        const auto current=ReadTimeline(heap,dc,slot);
        if(current.id!=action.id||current.token!=track.token||current.clock!=track.clock||
           current.loop||current.state<0||current.state>=3||
           !std::isfinite(current.time)||!std::isfinite(current.duration)||
           std::abs(current.duration-track.duration)>.001f||
           !heap.Contains(current.clock,0x18))return;
        const auto currentRecord=ds+size_t(slot)*0xa8;
        if(heap.Read<int32_t>(currentRecord)!=action.requested||
           heap.Read<uint8_t>(currentRecord+0xa1))return;
        const float target=std::min(float(phaseMs)*.001f,current.duration-.035f);
        // One forward snap per native track. Never rewind an animation that
        // the recipient's graph has already advanced beyond the source phase.
        if(target>current.time+.04f)Write(current.clock+0x14,target);
        action.phaseAlignedSourceToken=action.sourceToken;
        action.phaseAlignedTrackToken=current.token;
    };
    const auto actionActive=[&](int slot){
        if(slot<0||slot>28)return false;
        auto& action=n.playingTriggers[slot];
        if(action.id<0)return false;
        const auto record=ds+size_t(slot)*0xa8;
        const auto track=ReadTimeline(heap,dc,slot);
        const bool matches=heap.Read<int32_t>(record)==action.requested;
        const bool pending=heap.Read<uint8_t>(record+0xa1)!=0;
        alignTriggerPhase(slot,action,track,matches,pending);
        const bool corroborated=sourceHandoff(slot,action);
        if(matches&&!pending&&track.id==action.id&&corroborated)
            action.sourceHandoffConfirmed=true;
        const bool resolved=track.id==action.id;
        const bool expired=now>=action.deadline;
        const bool strandedEligible=network_animation::StrandedTriggerEligible(
            true,matches,pending,resolved,track.state,track.loop,
            hybrid_animation::CriticalClip(action.id),action.sourceHandoffConfirmed,
            expired,track.duration,track.time);
        const bool abandoned=strandedEligible&&
            action.progress.Observe(track.token,track.time,TickStamp());
        if(!strandedEligible)action.progress.Reset();
        // A legitimate action remains authoritative while its native clock
        // is progressing. Only a corroborated, stationary one-shot yields
        // the layer to a replacement; wall-clock expiry alone cannot do so.
        return !abandoned&&network_animation::ActionOwnsSlot(true,
            matches,pending,resolved,
            resolved&&TimelineEnded(track,action.sourceHandoffConfirmed),resolved&&track.loop,now<action.deadline);
    };
    uint32_t actionMask=0;
    const auto refreshActions=[&](){
        actionMask=0;
        for(int s=0;s<29;++s)if(actionActive(s))actionMask|=network_animation::SlotBit(s);
        for(int l=0;l<2;++l){
            const int s=n.layerSlot[l];
            const bool paired=l==0&&s==0&&actionActive(14)&&
                n.playingTriggers[14].id==n.layerId[0];
            if(actionActive(s)||paired)actionMask|=n.suspendedLoops[l];
            else n.suspendedLoops[l]=0;
        }
        remoteActionMask[index]=actionMask;
    };
    const auto maintainActionBindings=[&](){
        if(!actionMask)return;
        const auto controller=Controller(heap,entity);
        if(!controller||!heap.Contains(controller,0x80)||heap.Read<uintptr_t>(controller+8)!=dc)return;
        for(int slot=0;slot<29;++slot){
            auto& claim=n.playingTriggers[size_t(slot)];
            if(claim.id<0||claim.requested<0||
               !network_animation::LoopBlocked(actionMask,slot))continue;
            const auto record=ds+size_t(slot)*0xa8;
            const bool pending=heap.Read<uint8_t>(record+0xa1)!=0;
            const bool matches=heap.Read<int32_t>(record)==claim.requested;
            const auto track=ReadTimeline(heap,dc,slot);
            if(!network_animation::RepairActionBinding(true,matches,pending,
                track.id==claim.id,track.state,track.loop))continue;
            const int offset=network_animation::ActionControllerOffset(slot,claim.sourceLayer);
            if(offset<0||!heap.Contains(controller+size_t(offset),sizeof(uint64_t)))continue;
            const uint64_t expected=uint64_t(uint32_t(claim.id))|
                (uint64_t(uint32_t(slot))<<32);
            if(heap.Read<uint64_t>(controller+size_t(offset))!=expected)
                Write(controller+size_t(offset),expected);
        }
    };
    const bool validSample=network_animation::PlaybackSampleUsable(age);
    const bool newSnapshot=sampled!=n.lastAnimSample;
    const uint32_t previousMask=remoteActionMask[index].load();
    if(!validSample){SuspendRemote(index);return;}
    // Refresh action ownership on the frame thread even without packets.
    refreshActions();
    // The Mimic's own behavior controller can rewrite a layer handle during
    // a transition. Rebind only an exactly-owned, still-live one-shot track.
    maintainActionBindings();
    const bool nativeFirstEligible=ActionSampleUsable(age)&&snapshot[1]>0&&snapshot[57]>=0&&
        currentGrip==snapshot[57]&&snapshot[109]==0&&snapshot[108]>=0&&snapshot[108]==snapshot[8]&&
        snapshot[113]>=0&&(snapshot[116]&1)&&snapshot[116]/2<3&&ExplicitSlotRepeat(hints[0],0)&&
        (snapshot[111]<0||(snapshot[118]>=0&&(snapshot[121]&1)&&snapshot[121]/2<3))&&
        !hybrid_animation::CriticalClip(snapshot[108])&&!hybrid_animation::CriticalClip(snapshot[111])&&
        !OrdinaryAttack(snapshot[108])&&!remoteTriggerIds[index].Contains(snapshot[108])&&
        (snapshot[22]<0||ExplicitSlotRepeat(hints[0],14))&&
        !LoopBlocked(actionMask,0)&&!LoopBlocked(actionMask,14)&&
        (animationHooks.load()>0||animationSimpleHooks.load()>0);
    const bool hadNativeWindow=n.nativeLoop.until!=0;
    if(!nativeFirstEligible||n.nativeLoop.id!=snapshot[108]){
        n.nativeLoop.Cancel();remoteNativeLoopGrant[index]=0;
    }
    auto& repair=n.pairRepair;
    if(repair.id>=0){
        const bool same=now<repair.until&&ActionSampleUsable(age)&&snapshot[108]==repair.id&&snapshot[117]==repair.token&&
            snapshot[116]>=0&&!(snapshot[116]&1)&&
            SourceActionOpen(snapshot[113],snapshot[114],snapshot[116]/2,snapshot[115],age)&&
            snapshot[8]>=0&&snapshot[8]==snapshot[22]&&
            snapshot[111]==repair.id&&snapshot[112]==14&&snapshot[121]>=0&&!(snapshot[121]&1)&&
            SourceActionOpen(snapshot[118],snapshot[119],snapshot[121]/2,snapshot[120],age)&&
            actionActive(0)&&!actionActive(14)&&!ExplicitSlotRepeat(hints[0],14);
        if(!same)repair={};
        else if(now>=repair.retry){
            repair.retry=now+std::chrono::milliseconds(80);
            const auto upper=ReadTimeline(heap,dc,14);
            const auto record=ds+14*0xa8;
            const auto pending=heap.Read<uint8_t>(record+0xa1)!=0;
            const bool live=upper.id>=0&&upper.state>=0&&!TimelineEnded(upper)&&!upper.loop;
            const int request=heap.Read<int32_t>(record);
            const bool newPending=request==repair.id&&pending&&
                (repair.previousRequest!=repair.id||!repair.previousPending||
                 (upper.token>=0&&upper.token!=repair.previousTrackToken));
            const bool newResolved=request==repair.id&&!pending&&live&&upper.id==repair.id&&
                upper.token>=0&&upper.token!=repair.previousTrackToken;
            if(newPending||newResolved){
                n.clips[14]=repair.id;n.clipLoop[14]=false;remoteWanted[index][14]=repair.id;
                n.playingTriggers[14]={repair.id,repair.id,n.playingTriggers[0].deadline};
                n.playingTriggers[14].sourceLayer=0;
                n.playingTriggers[14].sourceToken=snapshot[117];
                const auto ctl=Controller(heap,entity);
                if(ctl&&heap.Read<uintptr_t>(ctl+8)==dc){
                    const uint64_t handle=uint64_t(uint32_t(repair.id))|(uint64_t(14)<<32);
                    if(heap.Read<uint64_t>(ctl+0x70)!=handle)Write(ctl+0x70,handle);
                }
                repair={};++bodyPairRepairs;refreshActions();
            }else if(!pending&&(!live||upper.id==repair.id)){
                if(submitClip(repair.id,14,1,false,false,n.playingTriggers[0].deadline)){
                    n.playingTriggers[14].sourceLayer=0;
                    n.playingTriggers[14].sourceToken=snapshot[117];
                    repair={};++bodyPairRepairs;refreshActions();
                }
                else ++bodyPairRepairFailed;
            }
        }
    }
    const bool released=(previousMask&~actionMask)!=0;
    const bool freshAction=network_animation::ActionSampleUsable(age);
    // Retry a fresh unconsumed event (e.g. temporary resource refusal),
    // even if its snapshot is unchanged. The ledger prevents duplicates.
    bool pendingAction=false;
    for(int l=0;l<2;++l){
        const int b=l==0?113:118,iw=l==0?108:111;
        const auto triggerAge=hybrid_animation::CriticalClip(snapshot[iw])?0:age;
        pendingAction|=freshAction&&snapshot[iw]>=0&&snapshot[b+3]>=0&&
            !(snapshot[b+3]&1)&&SourceActionOpen(snapshot[b],snapshot[b+1],snapshot[b+3]/2,snapshot[b+2],triggerAge)&&
            snapshot[b+4]>=0&&!n.triggers[l].Seen(snapshot[b+4]);
    }
    // Retry persistent recovery even when the sender's snapshot is unchanged.
    // Never use this path to replay a consumed action; the ledger remains authoritative.
    bool pendingRecovery=false;
    // Recovery cannot submit before the arbitration gate opens. Avoid
    // redundant native timeline reads on intervening render frames.
    if(released||now>=n.nextAnim)
    for(int l=0;l<2;++l){
        // The last owned slot may still be the retired action's special
        // slot. Inspect the desired repeat independently of that ownership.
        const int canonical=l==0?0:14;
        const int iw=l==0?108:111;
        const int advertised=snapshot[iw+1];
        int slot=n.layerSlot[l];
        if(advertised>=0&&advertised<=28&&snapshot[8+advertised]>=0&&
           network_animation::ExplicitSlotRepeat(hints[0],advertised))slot=advertised;
        else if(snapshot[8+canonical]>=0&&network_animation::ExplicitSlotRepeat(hints[0],canonical))slot=canonical;
        if(slot<0||slot>28||network_animation::LoopBlocked(actionMask,slot))continue;
        const int raw=snapshot[8+slot];
        const bool desired=raw>=0&&network_animation::ExplicitSlotRepeat(hints[0],slot);
        if(!desired)continue;
        const auto track=ReadTimeline(heap,dc,slot);
        const bool live=track.id>=0&&track.loop&&track.state>=0&&track.state<3&&
            SlotLoops(heap,ds,slot)&&heap.Read<int32_t>(ds+size_t(slot)*0xa8)==raw;
        const bool oldActionBinding=n.layerSlot[l]>=0&&!n.layerLoop[l]&&
            !actionActive(n.layerSlot[l]);
        pendingRecovery|=!live||oldActionBinding;
        // Native can retain a live repeat in its slot while the body handle
        // still points at the previous one-shot. Re-evaluate that binding
        // without waiting for (or fabricating) another source state change.
        if(live&&n.layerLoop[l]&&n.layerSlot[l]==slot&&n.layerId[l]==raw){
            const auto ctl=Controller(heap,entity);
            if(ctl&&heap.Read<uintptr_t>(ctl+8)==dc){
                const uint64_t expected=uint64_t(uint32_t(raw))|(uint64_t(uint32_t(slot))<<32);
                pendingRecovery|=heap.Read<uint64_t>(ctl+(l==0?0x78:0x70))!=expected;
            }
        }
    }
    // Restore the lease after a transient component suspension only while
    // the same accepted snapshot is still valid; expire on disconnect.
    remoteLease[index]=TickStamp()+network_animation::PlaybackLeaseRemaining(age);
    n.ordinaryLeaseHeld=true;
    // Trigger finished: restore bools immediately, do not wait the 35 ms gate.
    if(released)n.nextAnim={};
    if((pendingAction||pendingRecovery||hadNativeWindow||n.nativeLoop.until||network_animation::ReprocessContinuous(newSnapshot,previousMask,actionMask))&&
       (released||now>=n.nextAnim||(pendingAction&&newSnapshot))){
        n.nextAnim=now+std::chrono::milliseconds(released?10:30);n.lastAnimSample=sampled;
        NetState v=snapshot;
        if(newSnapshot)++netAnimSamples;
        if(!freshAction){
            if(newSnapshot)++netAnimFallbackSamples;
            // Only affirmative repeat evidence survives a delayed snapshot.
            // Old attack/interaction clips must never restart via raw slots.
            for(int slot=0;slot<29;++slot)
                if(!network_animation::ExplicitSlotRepeat(hints[0],slot))v[8+slot]=-1;
            for(int l=0;l<2;++l){
                const int iw=l==0?108:111,base=l==0?113:118,slot=v[iw+1];
                const bool loop=(v[base]>=0&&(v[base+3]&1)!=0)||
                    (slot>=0&&slot<=28&&network_animation::RepeatLayer(
                        v[iw],snapshot[8+slot],v[68],slot,hints[0],l==0));
                if(!loop){v[iw]=v[iw+1]=-1;std::fill_n(v.begin()+base,5,-1);}
            }
        }
        const auto requestLoops=[&](int id,int slot){
            if(id<0||slot<0||slot>28)return false;
            // The behavior/locomotion fallback is persistent, even when
            // the clip clock or asset metadata is temporarily unavailable.
            if(network_animation::LocomotionRepeat(id,slot,v[68]))return true;
            if(hints[0]>=0&&v[8+slot]==id)
                return network_animation::ExplicitSlotRepeat(hints[0],slot);
            for(int l=0;l<2;++l)
                if(n.layerLoop[l]&&n.layerId[l]==id&&n.layerSlot[l]==slot)return true;
            return AssetLoops(rt,heap,heap.Read<uintptr_t>(dc+0x10),id);
        };
        // Learn both resolved and requested IDs before any fallback executes.
        // A pending/requested ID can differ from the resolved clip ID.
        auto& triggerIds=remoteTriggerIds[index];
        const auto isTrigger=[&](int base){
            if(v[base]<0||v[base+3]<0||(v[base+3]&1))return false;
            const int iw=base==113?108:111,slot=v[iw+1];
            if(slot<0||slot>28||v[iw]<0)return false;
            // Only override inconsistent clock metadata when the lower
            // layer is explicitly the currently requested locomotion.
            if(!hybrid_animation::CriticalClip(v[iw])&&
               network_animation::RepeatLayer(v[iw],v[8+slot],v[68],slot,hints[0],base==113))return false;
            return true;
        };
        for(int l=0;l<2;++l){
            const int iw=l==0?108:111,base=l==0?113:118,other=l==0?111:108,otherBase=l==0?118:113;
            if(!isTrigger(base))continue;
            triggerIds.Remember(v[iw]);
            const int requested=v[8+v[iw+1]];
            const int persistent=v[otherBase]>=0&&!isTrigger(otherBase)?v[other]:-1;
            if(requested!=v[68]&&requested!=persistent)triggerIds.Remember(requested);
        }
        std::array<bool,29> reserved{};reserved[0]=true;
        const bool sourceBodyPair=v[8]>=0&&v[8]==v[22]&&
            (hints[0]<0||((hints[0]^(hints[0]>>14))&1)==0);
        const bool sharedTrigger=sourceBodyPair&&isTrigger(113)&&isTrigger(118)&&v[109]==0&&v[112]==14&&v[108]==v[111];
        const bool upperEnded=isTrigger(118)&&SourceTriggerEnded(v[118],v[119],v[121]/2);
        const bool splitUpperTrigger=!sharedTrigger&&isTrigger(118)&&v[112]==14&&!upperEnded;
        const bool independentUpper=v[112]==14&&v[111]>=0&&!sharedTrigger&&!upperEnded&&
            (!sourceBodyPair||v[111]!=v[108]||isTrigger(118)!=isTrigger(113));
        // Additional raw-slot evidence is used ONLY by continuous playback.
        const bool independentContinuousUpper=independentUpper||
            network_animation::IndependentUpperRepeat(v[8],v[22],hints[0]);
        unsigned budget=6;
        const auto releaseLoop=[&](int slot){
            const int id=n.clips[slot];
            const auto record=ds+size_t(slot)*0xa8;
            if(!budget||id<0||!n.clipLoop[slot]||remoteWanted[index][slot].load()!=id||
               heap.Read<int32_t>(record)!=id||!SlotLoops(heap,ds,slot))return false;
            --budget;
            const bool stopped=submitClip(-1,slot,-1,false,false)||heap.Read<int32_t>(record)!=id;
            if(stopped){
                n.clips[slot]=-1;n.clipLoop[slot]=false;
                remoteWanted[index][slot]=-1;n.stableSlots[slot]={};
            }
            return stopped;
        };
        refreshActions();
        for(int l=0;l<2;++l){
            const int iw=l==0?108:111,base=l==0?113:118;
            int id=v[iw],slot=v[iw+1];
            const bool timed=id>=0&&slot>=0&&slot<=28&&v[base]>=0;
            if(!freshAction&&l==1&&id<0&&!network_animation::IndependentUpperRepeat(v[8],v[22],hints[0])){
                n.layerMissing[l]={};n.layerPendingSince[l]={};
                const int old=n.layerSlot[l];if(old>=0&&old<=28)reserved[old]=true;
                continue; // a filtered stale action is not an explicit pose release
            }
            const bool sourceTrigger=isTrigger(base);
            const bool ending=timed&&sourceTrigger&&network_animation::SourceTriggerEnded(v[base],v[base+1],v[base+3]/2);
            bool loop=timed&&!sourceTrigger;
            auto& ledger=n.triggers[l];
            const int previousSlot=n.layerSlot[l];
            const bool previousLoop=n.layerLoop[l];
            const int previousId=n.layerId[l];
            const bool oldPair=l==0&&previousSlot==0&&previousLoop&&
                n.clips[0]>=0&&n.clips[14]==n.clips[0]&&n.clipLoop[14];
            const auto triggerAge=hybrid_animation::CriticalClip(id)?0:age;
            const bool newAction=sourceTrigger&&!ending&&v[base+4]>=0&&
                SourceActionOpen(v[base],v[base+1],v[base+3]/2,v[base+2],triggerAge)&&!ledger.Seen(v[base+4]);
            // Same-layer bools wait for actual destination completion. A
            // new genuine trigger token may still replace the previous action.
            const bool ownAction=actionActive(previousSlot)||(l==0&&previousSlot==0&&
                actionActive(14)&&n.playingTriggers[14].id==previousId);
            if(!newAction&&(ownAction||(!sourceTrigger&&network_animation::LoopBlocked(actionMask,slot)))){
                n.layerMissing[l]={};n.layerPendingSince[l]={};
                if(previousSlot>=0)reserved[previousSlot]=true;
                if(slot>=0&&slot<=28)reserved[slot]=true;
                continue;
            }
            const bool actionOwns=sourceTrigger&&ReplayTrigger(heap,index,n,v,entity,dc,ds,now,l,id,slot,base,
                ending,triggerAge,sourceBodyPair,sharedTrigger,splitUpperTrigger,independentUpper,
                ledger,triggerIds,reserved,budget,submitClip);
            if(newAction&&ledger.Seen(v[base+4])&&n.layerSlot[l]==slot&&!n.layerLoop[l]&&actionActive(slot)){
                // A changed layer can leave its old bool running on a
                // different native slot. Retire it only if we still own it.
                if(network_animation::RetireOldLoop(previousSlot,slot,n.layerSlot[1-l],previousLoop)){
                    n.suspendedLoops[l]|=network_animation::SlotBit(previousSlot);
                    releaseLoop(previousSlot);
                }
                // Remove an obsolete mirrored upper bool, but preserve an
                // explicitly independent source pose or independent action.
                const bool genuineUpper=independentUpper&&v[111]>=0&&
                    (isTrigger(118)||v[111]!=previousId)&&
                    (v[22]!=n.continuousRaw[0]||isTrigger(118));
                if(oldPair&&!genuineUpper&&!splitUpperTrigger&&slot!=14&&
                   n.clipLoop[14]&&!actionActive(14)){
                    n.suspendedLoops[l]|=network_animation::SlotBit(14);
                    releaseLoop(14);
                    if(n.layerSlot[1]==14&&n.layerLoop[1]){
                        n.layerId[1]=n.layerSlot[1]=-1;n.layerLoop[1]=false;
                        n.layerCandidate[1]={};n.layerMissing[1]={};n.layerPendingSince[1]={};n.tokenRetry[1]={};
                    }
                }
                refreshActions();
            }
            // A finished upper action may still have a resolved handle while
            // the sender already requests a distinct persistent upper pose.
            // Only explicit repeat evidence can replace it in this sample.
            const bool upperReplacement=l==1&&ending&&slot==14&&
                network_animation::IndependentUpperRepeat(v[8],v[22],hints[0])&&
                v[22]!=id&&slot!=n.layerSlot[0]&&!sourceBodyPair;
            if(actionOwns&&!upperReplacement){n.layerMissing[l]={};n.layerPendingSince[l]={};continue;}
            if(upperReplacement&&network_animation::LoopBlocked(actionMask,slot)){
                n.layerMissing[l]={};n.layerPendingSince[l]={};continue;
            }
            if(upperReplacement){
                reserved[slot]=false;
                ReplayContinuous(rt,heap,index,n,v,hints,entity,dc,ds,dp,now,l,v[22],slot,iw,
                    false,false,false,true,false,true,false,false,
                    triggerIds,reserved,budget,actionMask,requestLoops,releaseLoop,submitClip);
            }else ReplayContinuous(rt,heap,index,n,v,hints,entity,dc,ds,dp,now,l,id,slot,iw,
                timed,ending,sourceTrigger,loop,sourceBodyPair,independentContinuousUpper,splitUpperTrigger,nativeFirstEligible,
                triggerIds,reserved,budget,actionMask,requestLoops,releaseLoop,submitClip);
        }
        // A suspension is retried only if a previously owned repeat survived
        // the native stop; never spend budget restarting an active action.
        const uint32_t suspended=n.suspendedLoops[0]|n.suspendedLoops[1];
        for(int slot=0;slot<29;++slot)if(network_animation::LoopBlocked(suspended,slot)&&
            n.clipLoop[slot]&&!actionActive(slot))releaseLoop(slot);
        // Slot 0/14 and resolved body layers have exactly one writer.
        // Auxiliary one-shots are edge-triggered. Continuous slots are
        // monitored against the native track, not just the cached ID.
        for(int slot=0;slot<29;++slot){
            if(reserved[slot]||network_animation::LoopBlocked(actionMask,slot)){n.stableSlots[slot]={};continue;}
            // A still-running one-shot owns its slot until it ends or the
            // authoritative body controller replaces it.
            const auto& action=n.playingTriggers[slot];
            if(action.id>=0&&heap.Read<int32_t>(ds+size_t(slot)*0xa8)==action.requested)continue;
            const int id=v[8+slot];
            const bool stable=n.stableSlots[slot].Observe(id);
            if(!stable||!budget)continue;
            if(id<0){
                if(!network_animation::CanRetireFromAbsence(freshAction,true))continue;
                n.loopWatch[slot].Reset();
                // Stable absence releases an owned repeating slot. Native
                // one-shots can finish without receiving a stop command.
                if(n.clipLoop[slot]&&remoteWanted[index][slot].load()==n.clips[slot]&&
                   heap.Read<int32_t>(ds+size_t(slot)*0xa8)==n.clips[slot]&&SlotLoops(heap,ds,slot)&&
                   !releaseLoop(slot))continue;
                remoteWanted[index][slot]=-1;n.clips[slot]=-1;n.clipLoop[slot]=false;continue;
            }
            const bool loop=requestLoops(id,slot);
            if(!loop&&triggerIds.Contains(id)){n.stableSlots[slot]={};continue;}
            const bool same=id==n.clips[slot]&&n.clipLoop[slot]==loop;
            if(same&&!loop)continue; // never replay a one-shot just because it ended
            if(now<n.clipRetry[slot]&&(same||n.failedClip[slot]==id))continue;
            const auto current=ReadTimeline(heap,dc,slot);
            const auto record=ds+size_t(slot)*0xa8;
            const bool matches=heap.Read<int32_t>(record)==id&&SlotLoops(heap,ds,slot)==loop;
            int resolved=-1;
            for(int l=0;l<2;++l){
                const int iw=l==0?108:111;
                if(v[iw+1]==slot&&v[8+slot]==id)resolved=v[iw];
            }
            const bool live=loop?network_animation::ConfirmedRepeatTrack(id,resolved,current.id,matches,current.loop,current.state>=0&&current.state<3):
                current.id==id&&current.state>=0&&current.state<3&&!current.loop;
            if(live){
                // Live and matching: network already owns it. Do not re-issue.
                n.loopWatch[slot].Reset();n.clips[slot]=id;n.clipLoop[slot]=loop;remoteWanted[index][slot]=id;
                continue;
            }
            if(loop&&same&&!n.loopWatch[slot].Observe(id,false,matches&&
                (heap.Read<uint8_t>(record+0xa1)||current.id<0),TickStamp(),slot==0))continue;
            // One-shots are edge-triggered only from the timed layer path.
            // Never restart them from raw slot polling.
            if(!loop){n.stableSlots[slot]={};continue;}
            if(!freshAction&&!loop)continue;
            --budget;
            if(submitClip(id,slot,-1,false,loop)){++netAnimSlotChanges;if(same&&loop)++netLoopRecoveries;}
            else n.failedClip[slot]=id;
            n.clipRetry[slot]=now+std::chrono::milliseconds(
                network_animation::PersistentLoopRetryDelayMs(slot==0));
        }
        uint32_t protectedMask=0;
        for(int l=0;l<2;++l){
            const int slot=n.layerSlot[l];
            if(slot>=0&&slot<=28&&n.layerId[l]>=0&&remoteWanted[index][slot].load()>=0)
                protectedMask|=1u<<slot;
        }
        if(sourceBodyPair&&reserved[14]&&!independentContinuousUpper&&!splitUpperTrigger&&
           n.layerSlot[0]==0&&remoteWanted[index][14].load()==n.layerId[0])
            protectedMask|=1u<<14;
        // Explicitly owned auxiliary repeats and a confirmed paired base
        // layer also need protection from native competing requests.
        for(int slot=0;slot<29;++slot)
            if(n.clipLoop[slot]&&remoteWanted[index][slot].load()==n.clips[slot]&&n.clips[slot]>=0&&
               v[8+slot]==n.clips[slot]&&network_animation::ExplicitSlotRepeat(hints[0],slot)&&
               !network_animation::LoopBlocked(actionMask,slot))protectedMask|=1u<<slot;
        remoteProtected[index]=protectedMask;
    }
    // Handoff after arbitration: retire an obsolete pose only after a
    // different base handle is backed by a live native track.
    unsigned releaseBudget=2;
    for(int slot=0;slot<29;++slot){
        const auto trigger=n.playingTriggers[slot];
        if(trigger.id<0)continue;
        if(Component(heap,entity)!=dc||Slots(heap,dc)!=ds){
            SuspendRemote(index);return;
        }
        const auto record=ds+size_t(slot)*0xa8;
        const int request=heap.Read<int32_t>(record);
        const bool cached=n.clips[slot]==trigger.requested&&!n.clipLoop[slot];
        const int wanted=remoteWanted[index][slot].load();
        // Never clear a new request, a live repeat, or another owner's slot.
        const bool owned=cached&&(wanted==trigger.requested||wanted<0);
        const auto track=ReadTimeline(heap,dc,slot);
        const bool pending=heap.Read<uint8_t>(record+0xa1)!=0;
        const bool corroborated=sourceHandoff(slot,trigger);
        const bool expired=now>=trigger.deadline;
        auto& progress=n.playingTriggers[slot].progress;
        bool abandoned=false;
        if(network_animation::StrandedTriggerEligible(owned,request==trigger.requested,
            pending,track.id==trigger.id,track.state,track.loop,
            hybrid_animation::CriticalClip(trigger.id),corroborated,expired,
            track.duration,track.time)){
            abandoned=progress.Observe(track.token,track.time,TickStamp());
        }else progress.Reset();
        const auto decision=network_animation::TriggerRelease(owned,request==trigger.requested,
            pending,track.id==trigger.id,track.state,track.loop,expired,TimelineEnded(track,corroborated),abandoned);
        if(decision==network_animation::TriggerReleaseDecision::Keep)continue;
        if(decision==network_animation::TriggerReleaseDecision::Stop){
            if(!releaseBudget||now<trigger.nextRelease)continue;
            const auto ctl=Controller(heap,entity);
            if(!ctl||heap.Read<uintptr_t>(ctl+8)!=dc)continue;
            const auto lower=heap.Read<std::array<uint32_t,2>>(ctl+0x78);
            const auto upper=heap.Read<std::array<uint32_t,2>>(ctl+0x70);
            const bool boundLower=lower[1]==uint32_t(slot);
            const bool boundUpper=upper[1]==uint32_t(slot);
            bool replacementLive=false;
            if(lower[1]<=28&&!boundLower&&heap.Read<uint32_t>(ds+size_t(lower[1])*0xa8)==lower[0]){
                const auto next=ReadTimeline(heap,dc,int(lower[1]));
                replacementLive=next.id>=0&&next.state>=0&&!TimelineEnded(next)&&
                    !heap.Read<uint8_t>(ds+size_t(lower[1])*0xa8+0xa1);
                // A stranded mid-clip, unlike a completed pose, can only be
                // removed after the confirmed network-owned repeat has taken over.
                if(abandoned&&!TimelineEnded(track,corroborated)){
                    const int resolved=snapshot[109]==int(lower[1])&&snapshot[8+lower[1]]==int32_t(lower[0])?snapshot[108]:-1;
                    const bool ownedRepeat=n.clipLoop[lower[1]]&&SlotLoops(heap,ds,int(lower[1]))&&
                        n.clips[lower[1]]==int32_t(lower[0])&&remoteWanted[index][lower[1]].load()==int32_t(lower[0]);
                    replacementLive=replacementLive&&ConfirmedRepeatTrack(int32_t(lower[0]),resolved,next.id,
                        ownedRepeat,next.loop,next.state>=0&&next.state<3);
                }
            }
            const int partner=slot==0?14:slot==14?0:-1;
            const bool partnerActive=partner>=0&&n.playingTriggers[partner].id==trigger.id&&
                n.playingTriggers[partner].deadline==trigger.deadline&&actionActive(partner);
            // A stale logical upper binding is not a live source action.
            // Retire it only on affirmative, fresh source evidence; preserve
            // uncertain, independent or still-playing upper layers.
            const bool sourceUpperEnded=snapshot[118]>=0&&!(snapshot[121]&1)&&
                network_animation::SourceTriggerEnded(snapshot[118],snapshot[119],snapshot[121]/2);
            const bool sourceUpperAbsent=snapshot[111]<0&&snapshot[22]<0;
            const bool sourceIndependentRepeat=network_animation::IndependentUpperRepeat(snapshot[8],snapshot[22],hints[0]);
            const bool sourceUpperReplaced=freshAction&&snapshot[111]>=0&&
                snapshot[111]!=trigger.id&&snapshot[112]!=slot&&snapshot[118]>=0&&
                ((snapshot[121]&1)?snapshot[121]/2<3:
                    !SourceTriggerEnded(snapshot[118],snapshot[119],snapshot[121]/2));
            const bool obsoleteUpper=freshAction&&!sourceIndependentRepeat&&
                (sourceUpperEnded||sourceUpperAbsent||sourceUpperReplaced);
            const bool upperOwned=n.layerSlot[1]==slot&&!obsoleteUpper;
            if(!hybrid_animation::CanReleasePose(boundLower,boundUpper,upperOwned,replacementLive,partnerActive)){
                ++netTriggerHandoffDeferred;continue;
            }
            --releaseBudget;
            n.playingTriggers[slot].nextRelease=now+std::chrono::milliseconds(500);
            if(!submitClip(-1,slot,-1,false,false)&&heap.Read<int32_t>(record)==trigger.requested){
                ++netTriggerReleaseRetries;continue;
            }
            if(track.loop)++netTriggerLoopsStopped;else ++netTriggerPosesReleased;
            if(abandoned&&!TimelineEnded(track,corroborated))++strandedPoseReleases;
            if(obsoleteUpper&&n.layerSlot[1]==slot&&!n.layerLoop[1]){
                n.layerId[1]=n.layerSlot[1]=-1;n.layerCandidate[1]={};n.layerMissing[1]={};n.layerPendingSince[1]={};n.tokenRetry[1]={};
            }
        }
        // Clear only the retired action's claim, not an independently
        // replaced clip. Leave the source token ledger intact.
        if(owned){
            if(remoteWanted[index][slot].load()==trigger.requested){
                remoteWanted[index][slot]=-1;
                remoteProtected[index].fetch_and(~network_animation::SlotBit(slot));
            }else if(remoteWanted[index][slot].load()<0){
                remoteProtected[index].fetch_and(~network_animation::SlotBit(slot));
            }
            n.clips[slot]=-1;n.clipLoop[slot]=false;n.loopWatch[slot].Reset();
        }else if(n.clips[slot]<0&&remoteWanted[index][slot].load()<0){
            remoteProtected[index].fetch_and(~network_animation::SlotBit(slot));
        }
        n.playingTriggers[slot]={};++netTriggerClaimsReleased;
    }
    const auto maskBeforeCleanup=actionMask;
    refreshActions();
    if((maskBeforeCleanup&~actionMask)!=0){
        // A release in the final cleanup must not lose its falling edge
        // before the next arbitration pass reads remoteActionMask.
        n.lastAnimSample={};n.nextAnim={};
    }
    // Evaluate the owned repeating clocks each frame, independently of the
    // network arbitration gate. Triggers keep their native timeline untouched.
    for(int l=0;l<2;++l){
        if(network_animation::LoopBlocked(actionMask,n.layerSlot[l]))n.phase[l]={};
        else ReconcileTimeline(heap,local,dc,ds,index,n,snapshot,l,now,sampled);
    }
    AdvanceRemoteGraph(rt,heap,local,entity,spawned,index,n,graph,now);
}
} // namespace dsr::player_mimic::animation
