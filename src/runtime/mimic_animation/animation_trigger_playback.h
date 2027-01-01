#pragma once
#include "runtime/mimic_animation/animation_native.h"
#include "runtime/hybrid_animation/action_handoff.h"
#include "runtime/hybrid_animation/critical_capture.h"

namespace dsr::player_mimic::animation {
// Returns true when the action owns this layer for the sample.
template<class SubmitClip>
inline bool ReplayTrigger(const Heap& heap,size_t index,RemoteState& n,const NetState& v,
    uintptr_t entity,uintptr_t dc,uintptr_t ds,Clock::time_point now,int l,int id,int slot,int base,
    bool ending,int64_t sampleAge,bool sourceBodyPair,bool sharedTrigger,bool splitUpperTrigger,bool independentUpper,
    network_animation::TriggerLedger& ledger,network_animation::TriggerIds& triggerIds,
    std::array<bool,29>& reserved,unsigned& budget,SubmitClip&& submitClip){

                if(l<0||l>1||slot<0||slot>28||id<0||id>0xffffff||base<0||size_t(base)+4>=v.size()||!heap.Contains(ds,29*0xa8))return true;
                const int token=v[base+4];
                // Missing tokens cannot be deduplicated. Leave the native
                // track alone until the sender provides a real instance.
                const int duration=v[base+1],elapsed=v[base];
                const bool expired=ending||!network_animation::SourceActionOpen(
                    elapsed,duration,v[base+3]/2,v[base+2],sampleAge);
                if(token<0){
                    if(expired)return false;
                    reserved[slot]=true;return true;
                }
                const bool duplicate=ledger.Seen(token)||(l==1&&sharedTrigger);
                // Passive/native presentation can clear the remote writer's
                // claims while preserving the token watermark. On return,
                // re-adopt only the exact already-running native one-shot
                // represented by the last consumed source token; never replay it.
                const bool consumedInstance=ledger.consumed==token||
                    (l==1&&sharedTrigger&&n.triggers[0].consumed==v[117]);
                if(duplicate&&consumedInstance&&n.playingTriggers[slot].id<0&&
                   sampleAge>=0&&sampleAge<=300){
                    const auto record=ds+size_t(slot)*0xa8;
                    const int requested=heap.Read<int32_t>(record);
                    const bool pending=heap.Read<uint8_t>(record+0xa1)!=0;
                    const auto current=ReadTimeline(heap,dc,slot);
                    const bool matches=requested==id||
                        (requested==v[8+slot]&&triggerIds.Contains(requested));
                    const bool alreadyRunning=!pending&&matches&&requested>=0&&
                        current.id==id&&current.token>=0&&current.state>=1&&current.state<3&&
                        !current.loop&&!SlotLoops(heap,ds,slot)&&!TimelineEnded(current)&&
                        std::isfinite(current.time)&&std::isfinite(current.duration)&&
                        current.duration>.035f&&current.duration<=120.f;
                    if(alreadyRunning){
                        auto& claim=n.playingTriggers[slot];
                        claim={id,requested,now+std::chrono::milliseconds(250)};
                        claim.sourceLayer=l;
                        claim.sourceToken=token;
                        // It was already advancing during passive ownership:
                        // preserve its current phase instead of seeking again.
                        claim.phaseAlignedSourceToken=token;
                        claim.phaseAlignedTrackToken=current.token;
                        n.clips[slot]=requested;n.clipLoop[slot]=false;
                        remoteWanted[index][slot]=requested;
                        n.layerId[l]=id;n.layerSlot[l]=slot;n.layerLoop[l]=false;
                        n.layerCandidate[l]={};n.layerMissing[l]={};n.layerPendingSince[l]={};
                        const int offset=network_animation::ActionControllerOffset(slot,l);
                        const auto ctl=Controller(heap,entity);
                        if(offset>=0&&ctl&&heap.Read<uintptr_t>(ctl+8)==dc)
                            Write(ctl+size_t(offset),uint64_t(uint32_t(id))|
                                (uint64_t(uint32_t(slot))<<32));
                        if(!ledger.Seen(token))ledger.Consume(token);
                        ++netTriggerReattached;
                    }
                }
                if(expired||duplicate){
                    // A paired upper action is represented by the lower
                    // writer only after that writer actually accepted it.
                    if(!ledger.Seen(token)&&(!(l==1&&sharedTrigger)||expired||
                        n.triggers[0].Seen(v[117]))){
                        ledger.Consume(token);
                        if(expired)++netTriggersExpired;
                    }
                    if(duplicate)++netTriggersIgnored;
                }else{
                    const bool upperOnFreePairSlot=slot==14&&splitUpperTrigger;
                    const bool slotAvailable=l==0||(slot!=n.layerSlot[0]&&(!reserved[slot]||upperOnFreePairSlot));
                    if(slotAvailable&&budget&&(n.failedTrigger[l]!=token||now>=n.triggerRetry[l])){
                        // Lease only the remaining source lifetime, with bounded native grace.
                        const auto deadline=now+std::chrono::milliseconds(duration-network_animation::SourceElapsedAt(elapsed,v[base+2],sampleAge)+250);
                        const auto record=ds+size_t(slot)*0xa8;
                        const int requested=heap.Read<int32_t>(record);
                        const auto current=ReadTimeline(heap,dc,slot);
                        // A raw fallback may already have started this action before
                        // its first timed sample. Adopt only that untracked playback.
                        const bool matches=requested==id||(requested==v[8+slot]&&triggerIds.Contains(requested));
                        const bool pair=l==0&&slot==0&&sourceBodyPair&&!independentUpper&&!splitUpperTrigger;
                        // A paired action must replace both old repeat requests.
                        // Do not adopt just its lower track and leave a bool on 14.
                        const bool adopt=!pair&&hybrid_animation::CanAdoptAction(ledger.consumed>=0,n.layerId[l]==id)&&
                            n.playingTriggers[slot].id<0&&requested>=0&&n.clips[slot]==requested&&matches&&
                            ((current.id==id&&current.state>=0&&!TimelineEnded(current)&&!current.loop)||
                             (heap.Read<uint8_t>(record+0xa1)&&!SlotLoops(heap,ds,slot)));
                        if(!adopt)--budget;
                        if(adopt||submitClip(id,slot,l,pair,false,deadline)){
                            if(adopt){
                                n.playingTriggers[slot]={id,requested,deadline};
                                n.playingTriggers[slot].sourceLayer=l;
                                n.clipLoop[slot]=false;
                                remoteWanted[index][slot]=requested;
                                const auto ctl=Controller(heap,entity);
                                if(ctl&&heap.Read<uintptr_t>(ctl+8)==dc)
                                    Write(ctl+(l==0?0x78:0x70),uint64_t(uint32_t(requested))|(uint64_t(uint32_t(slot))<<32));
                            }
                            else ++netAnimRestarts;
                            if(ledger.consumed>=0&&n.layerId[l]==id)++netTriggerContinuations;
                            n.playingTriggers[slot].sourceToken=token;
                            const auto& pairedUpper=n.playingTriggers[14];
                            if(pair&&pairedUpper.id==id&&pairedUpper.requested==id&&
                               pairedUpper.sourceLayer==l&&pairedUpper.deadline==deadline&&
                               n.clips[14]==id&&remoteWanted[index][14].load()==id)
                                n.playingTriggers[14].sourceToken=token;
                            ledger.Consume(token);++netTriggersPlayed;
                            n.failedTrigger[l]=-1;n.triggerRetry[l]={};n.tokenRetry[l]={};
                            n.loopWatch[slot].Reset();
                            if(hybrid_animation::CriticalClip(id)){++netCriticalPlayed;netLastCriticalId=id;}
                            // Keep the previous loop's ownership until the
                            // controller explicitly stops it after submission.
                            if(n.layerSlot[l]>=0&&n.layerSlot[l]<=28&&n.layerSlot[l]!=slot&&
                               n.layerSlot[l]!=n.layerSlot[1-l]&&!n.clipLoop[n.layerSlot[l]])
                                remoteWanted[index][n.layerSlot[l]]=-1;
                            n.layerId[l]=id;n.layerSlot[l]=slot;n.layerLoop[l]=false;
                            n.layerCandidate[l]={};n.layerMissing[l]={};
                        }else{
                            n.failedTrigger[l]=token;
                            n.triggerRetry[l]=now+std::chrono::milliseconds(150);
                        }
                    }
                }
                const auto reserveAction=[&](){
                    reserved[slot]=true;
                    if(l==0&&slot==0&&sourceBodyPair&&!independentUpper&&!splitUpperTrigger)reserved[14]=true;
                    if(n.layerSlot[l]>=0&&n.layerSlot[l]<=28)reserved[n.layerSlot[l]]=true;
                };
                // Both layers use the same ownership rule after a consumed
                // or expired event. Shared upper actions still defer to a
                // live lower claim when the native body pair owns both.
                if(!ending&&!expired&&!duplicate){reserveAction();return true;}
                const auto owns=[&](int s){
                    if(s<0||s>28)return false;
                    const auto& claim=n.playingTriggers[s];
                    if(claim.id<0||now>=claim.deadline+std::chrono::milliseconds(500))return false;
                    const auto record=ds+size_t(s)*0xa8;
                    const auto track=ReadTimeline(heap,dc,s);
                    const bool resolved=track.id==claim.id&&track.state>=0;
                    return network_animation::ActionOwnsSlot(true,heap.Read<int32_t>(record)==claim.requested,
                        heap.Read<uint8_t>(record+0xa1)!=0,resolved,resolved&&TimelineEnded(track,ending||claim.sourceHandoffConfirmed),
                        resolved&&track.loop,now<claim.deadline);
                };
                if(owns(slot)||(l==1&&sharedTrigger&&n.layerId[0]==id&&owns(n.layerSlot[0]))){
                    reserveAction();return true;
                }
            
    return false;
}
} // namespace dsr::player_mimic::animation
