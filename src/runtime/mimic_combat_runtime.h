#pragma once
#include "runtime/mimic_combat.h"
#include "runtime/mimic_combat_state.h"
#include "runtime/mimic_animation/native_pair_observer.h"
#include "runtime/mimic_impact.h"
#include "runtime/mimic_combat_guard.h"
#include "runtime/mimic_parry_policy.h"
#include "runtime/mimic_animation/animation_native.h"
#include "runtime/mimic_animation/animation_continuous.h"
#include "runtime/mimic_invasion.h"
#include "runtime/mimic_runtime_access.h"
#include "runtime/mimic_animation/animation_controller.h"
#include "runtime/mimic_animation/pair_alignment.h"
#include "common/log.h"
#include <algorithm>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace dsr::player_mimic::combat {
using namespace runtime_access;
inline constexpr uint64_t kNativeDurability=0x254c78,kWeaponId=0x251a58;
struct Binding {
    uintptr_t actor=0,profile=0;
    Packet packet{};
    Clock::time_point at{};
    int32_t key=0;
    uintptr_t manager=0;
    std::size_t slot=0;
    int32_t logicalSlot=-1,generation=0,map=0;
    uint64_t receiptEpoch=0;
    invasion::Role role=invasion::Role::Offline;
};
inline std::mutex combatMutex;
inline std::array<Binding,5> targets{};
inline constexpr std::array<int,4> kParryProbeSlots{0,14,12,28};
struct ParryProbe {
    bool valid=false;
    std::array<parry::TrackMark,kParryProbeSlots.size()> tracks{};
};
// Read-only native combat snapshot used to compare the two participants
// around an already-authorized contact. It never grants gameplay authority.
struct ParryNativeState {
    int32_t hp=-1,stability=-1,stabilityCap=-1;
    uint32_t hpFlags=0,targetFlags=0;
    animation::CriticalObservation critical{};
    bool valid=false;
};
struct ParryTrace {
    Binding binding{};
    uintptr_t local=0,attacker=0,victim=0;
    uint64_t serial=0;
    parry::TraceClock clock{};
    ParryProbe attackerPrior{},defenderPrior{};
    ParryNativeState attackerNativePrior{},defenderNativePrior{};
    int32_t hpBefore=0;
    bool incoming=false,eligibilityOnly=false;
};
// Two directions per logical peer; hooks and frame thread use combatMutex.
// The bitmask avoids sampling or acquiring a mutex on ordinary idle frames.
inline std::array<std::array<ParryTrace,2>,5> parryTraces{};
inline std::atomic<uint32_t> parryTraceMask{0};
inline std::atomic<uint64_t> parryTraceSerial{0};
inline std::atomic<unsigned> parryProcessProbes{0},parryEligibilityProbes{0};
inline void ClearParryTraceLocked(size_t index){
    parryTraces[index]={};
    parryTraceMask.fetch_and(~(uint32_t(1)<<index),std::memory_order_relaxed);
}
inline void ClearParryTracesLocked(){
    parryTraces={};parryTraceMask.store(0,std::memory_order_relaxed);
}
struct GuardBinding {
    Binding identity{};
    std::array<guard::Window,2> layers{};
};
inline std::array<GuardBinding,5> attackGuards{};
inline std::array<std::atomic<unsigned>,size_t(guard::Verdict::Count)> guardCounts{};
inline std::atomic<unsigned> guardUnbound{0};
inline int64_t GuardStamp(Clock::time_point at){
    return std::chrono::duration_cast<std::chrono::milliseconds>(at.time_since_epoch()).count();
}
inline bool SameBinding(const Binding& a,const Binding& b){
    return a.actor&&a.actor==b.actor&&a.profile==b.profile&&a.key==b.key&&a.manager==b.manager&&
        a.slot==b.slot&&a.logicalSlot==b.logicalSlot&&a.generation==b.generation&&a.map==b.map&&
        a.receiptEpoch==b.receiptEpoch&&a.role==b.role;
}
inline guard::Native GuardTrack(const Heap& heap,uintptr_t component,int slot){
    const auto slots=animation::Slots(heap,component);
    if(!slots||slot<0||slot>28)return {};
    const auto record=slots+size_t(slot)*0xa8;
    const bool pending=heap.Read<uint8_t>(record+0xa1)!=0;
    const auto request=heap.Read<int32_t>(record);
    const bool requestLoop=animation::SlotLoops(heap,slots,slot);
    const auto t=animation::ReadTimeline(heap,component,slot);
    if(animation::Slots(heap,component)!=slots||
       (heap.Read<uint8_t>(record+0xa1)!=0)!=pending||
       heap.Read<int32_t>(record)!=request||animation::SlotLoops(heap,slots,slot)!=requestLoop||
       !guard::CoherentPendingAttack(pending,request,requestLoop,t.id,t.loop)){
        guard::Native unresolved{};unresolved.pending=true;return unresolved;
    }
    if(!t.clock||t.id<0||!std::isfinite(t.time)||!std::isfinite(t.duration)||
       t.time<0.f||t.time>120.25f||t.duration<=0.f||t.duration>120.f)return {};
    return {t.id,t.token,int(t.time*1000.f),int(t.duration*1000.f),t.state,t.clock,t.loop||requestLoop};
}
// combatMutex owns both the binding and its two fixed-capacity leases.
// No native function calls or allocation in the hit hot path.
inline bool GuardAttack(const Heap& heap,const Binding& b,Clock::time_point now){
    std::lock_guard lock(combatMutex);
    if(b.logicalSlot<0||size_t(b.logicalSlot)>=targets.size()||!SameBinding(b,targets[size_t(b.logicalSlot)])){
        ++guardUnbound;return false;
    }
    const auto component=Component(heap,b.actor);
    const auto stamp=GuardStamp(now);
    auto& g=attackGuards[size_t(b.logicalSlot)];
    guard::Verdict last=guard::Verdict::NoAction;
    bool allowed=false;
    for(auto& w:g.layers){
        if(w.source.token<=0&&!w.closed)continue;
        const auto result=w.closed?w.stopReason:w.Check(GuardTrack(heap,component,w.source.slot),stamp);
        if(result==guard::Verdict::Allow)allowed=true;
        else if(result!=guard::Verdict::NoAction||last==guard::Verdict::NoAction)last=result;
    }
    ++guardCounts[size_t(allowed?guard::Verdict::Allow:last)];
    return allowed;
}
struct ReceiptEntry {HitReceipt values{};Clock::time_point at{};};
inline std::mutex receiptMutex;
inline std::array<ReceiptEntry,kReceiptLimit> receipts{};
inline uint32_t receiptSequence=0;
inline std::atomic<uint64_t> receiptEpoch{1};
inline void RecordHostReceipt(const Binding& b,int32_t before,int32_t after){
    std::lock_guard lock(receiptMutex);
    if(!netEnabled.load()||!netHosting.load()||b.receiptEpoch!=receiptEpoch.load()||receiptSequence>=0x7fffffffu)return;
    HitReceipt row{int32_t(receiptSequence+1),b.map,b.logicalSlot,b.generation,before,after,0};
    if(!ValidHitReceipt(row))return;
    ++receiptSequence;receipts[(receiptSequence-1)%kReceiptLimit]={row,Clock::now()};
}
inline std::vector<int32_t> HostReceipts(){
    std::lock_guard lock(receiptMutex);std::vector<int32_t> out;
    if(!netEnabled.load()||!netHosting.load())return out;
    const auto now=Clock::now();
    const uint32_t first=receiptSequence>kReceiptLimit?receiptSequence-uint32_t(kReceiptLimit)+1:1;
    for(uint32_t seq=first;seq<=receiptSequence;++seq){
        const auto& item=receipts[(seq-1)%kReceiptLimit];
        if(item.values[0]!=int32_t(seq))continue;
        auto v=item.values;const auto age=std::chrono::duration_cast<std::chrono::milliseconds>(now-item.at).count();
        if(age<0||age>3000)continue;
        v[6]=int32_t(age);out.insert(out.end(),v.begin(),v.end());
    }
    return out;
}
// PvP is a separate event stream: calculated damage, observed critical
// reactions, and zero-damage native pair evidence. No NPC diagnostics.
inline std::mutex pvpMutex;
inline constexpr int32_t kUnknownPvpStability=-2147483647-1;
struct PvpReceiptEntry {
    HitReceipt values{};Clock::time_point at{};int reaction=-1,reactionSlot=-1;
    animation::PairEvidence pair{};
    int32_t pairInstance=0,impact=0,stabilityBefore=kUnknownPvpStability,stabilityAfter=kUnknownPvpStability;
    int32_t reactionToken=-1,presentationStages=0;
    animation::pair_alignment::Transform initialVictimPose{};
    bool hasInitialVictimPose=false;
    int32_t alignmentFrame=0;
};
inline std::array<PvpReceiptEntry,kReceiptLimit> pvpReceipts{};
inline uint32_t pvpSequence=0;
struct PvpPending {
    int32_t slot,generation,map,damage,reaction,reactionSlot;
    animation::PairEvidence pair{};
    Clock::time_point at,evidenceAt;
    int32_t sequence=0,pairInstance=0,impact=0,stabilityBefore=0,stabilityAfter=0,reactionToken=-1,presentationStages=0;
    std::string participant,session;
    uint64_t epoch=0;
    animation::pair_alignment::Transform initialVictimPose{};
    bool hasInitialVictimPose=false;
    int32_t alignmentFrame=0;
};
inline std::vector<PvpPending> pvpPending;
enum class PvpReceiptState:uint8_t { Empty, Pending, Applied, Discarded };
struct PvpSeenEntry {
    int32_t slot=-1,generation=0,map=0,sequence=0;
    int32_t pairInstance=0,pairPhase=-1,damage=0;
    std::string participant,session;
    uint64_t epoch=0;
    PvpReceiptState state=PvpReceiptState::Empty;
};
inline std::array<PvpSeenEntry,128> pvpSeen{};
inline size_t pvpSeenCursor=0;
constexpr int32_t PvpPairPhase(animation::PairEvidence pair){
    if(!pair.Valid())return -1;
    return pair.Local()==1||pair.Local()==2?0:
        pair.Local()==3||pair.Local()==4?1:2;
}
inline bool SamePvpIdentity(const PvpSeenEntry& prior,const PvpPending& hit){
    return prior.state!=PvpReceiptState::Empty&&prior.epoch==hit.epoch&&prior.slot==hit.slot&&
        prior.generation==hit.generation&&prior.map==hit.map&&prior.sequence==hit.sequence&&
        prior.participant==hit.participant&&prior.session==hit.session;
}
inline void SetPvpReceiptState(const PvpPending& hit,PvpReceiptState state){
    std::lock_guard lock(pvpMutex);
    for(auto& prior:pvpSeen)if(SamePvpIdentity(prior,hit)){
        prior.state=state;return;
    }
}
struct PvpReceiptSettlement {
    const PvpPending& hit;
    PvpReceiptState state=PvpReceiptState::Discarded;
    explicit PvpReceiptSettlement(const PvpPending& value):hit(value){}
    ~PvpReceiptSettlement(){SetPvpReceiptState(hit,state);}
    void Deferred(){state=PvpReceiptState::Pending;}
    void Applied(){state=PvpReceiptState::Applied;}
};
// Local native contact is independent of network claims. Never serialize it.
struct IncomingContact {
    uintptr_t victim=0,attacker=0,profile=0,manager=0;
    int32_t generation=0,map=0,key=0;
    uint64_t epoch=0;
    Clock::time_point at{};
    uint64_t serial=0;
};
inline std::array<IncomingContact,5> incomingContacts{};
inline uint64_t incomingContactSerial=0;
inline impact::Journal<> localImpacts{};
struct PvpPresentationObservation {
    uintptr_t peer=0,profile=0,manager=0;
    int32_t slot=-1,generation=0,map=0,key=0,param=-1,phase=-1,reaction=-1;
    uint64_t epoch=0;
    Clock::time_point at{};
    impact::Feedback feedback{};
    uintptr_t victim=0,victimProfile=0;
};
inline std::array<PvpPresentationObservation,32> pvpPresentations{};
inline size_t pvpPresentationCursor=0;
inline std::atomic<unsigned> impactQueued{0},impactDropped{0},impactAccepted{0},
    impactOrdinary{0},impactPaired{0},impactPairObserved{0},impactPairAttempts{0},impactPairSubmitted{0},impactPairRejected{0};
inline std::atomic<int32_t> impactLastLoss{0},impactLastIntensity{0},impactLastCalculated{0};
inline std::atomic<unsigned> impactStabilityRecovered{0},impactEffectsDispatched{0},impactImpulseDispatched{0},
    impactReactionDispatched{0},impactNoReactionDispatch{0},impactReactionTrackObserved{0};
inline std::atomic<unsigned> impactReceiptStabilityRecovered{0},impactReceiptBalanceCrossed{0};
inline void RecordLocalImpact(const Binding& b,uintptr_t victim,uintptr_t victimProfile,
                              impact::Change change,impact::Route route,int32_t param=-1,impact::PairVisual visual={},
                              impact::Feedback feedback={},int32_t receiptSequence=0,int32_t pairInstance=0,
                              int32_t pairPhase=-1){
    impact::Event event{victim,victimProfile,b.actor,b.profile,b.manager,b.logicalSlot,
        b.generation,b.map,b.key,b.receiptEpoch,GuardStamp(Clock::now()),route,param,change,visual,0,feedback,
        receiptSequence,pairInstance,pairPhase};
    std::lock_guard lock(pvpMutex);
    if(event.Valid()&&route==impact::Route::Paired){
        const auto& contact=incomingContacts[size_t(event.slot)];
        if(contact.victim==victim&&contact.attacker==b.actor&&contact.profile==b.profile&&
           contact.manager==b.manager&&contact.key==b.key&&contact.generation==b.generation&&
           contact.map==b.map&&contact.epoch==event.epoch&&event.ContactFits(GuardStamp(contact.at)))
            event.contactSerial=contact.serial;
    }
    if(!netEnabled.load()||b.receiptEpoch!=receiptEpoch.load()||!localImpacts.Push(event)){
        ++impactDropped;return;
    }
    // Only native observations may be matched with a later network receipt.
    // Re-inserting feedback copied from a receipt could consume it again
    // for an unrelated subsequent hit.
    if(receiptSequence==0&&feedback.HasPresentationEvidence()){
        pvpPresentations[pvpPresentationCursor++%pvpPresentations.size()]={
            b.actor,b.profile,b.manager,b.logicalSlot,b.generation,b.map,b.key,
            route==impact::Route::Paired?param:-1,
            route==impact::Route::Paired?(visual.Valid()?visual.phase:pairPhase):-1,
            feedback.reactionTrack,b.receiptEpoch,Clock::now(),feedback,victim,victimProfile};
    }
    ++impactQueued;
}
inline impact::Feedback ConsumePvpPresentation(const Binding& b,int32_t param,int32_t phase,
                                               int32_t reaction,Clock::time_point evidenceAt,
                                               uintptr_t victim,uintptr_t victimProfile){
    const bool paired=param>=0&&phase>=0&&phase<=1;
    if(b.logicalSlot<0||b.logicalSlot>=5||(!paired&&(param!=-1||phase!=-1))||
       evidenceAt==Clock::time_point{}||!victim||!victimProfile)return {};
    std::lock_guard lock(pvpMutex);
    const auto now=Clock::now();
    PvpPresentationObservation* best=nullptr;
    auto bestDistance=Clock::duration::max();
    std::array<PvpPresentationObservation*,32> closeContacts{};
    size_t closeCount=0;
    for(auto& observed:pvpPresentations){
        if(observed.victim!=victim||observed.victimProfile!=victimProfile||observed.peer!=b.actor||observed.profile!=b.profile||observed.manager!=b.manager||
           observed.slot!=b.logicalSlot||observed.generation!=b.generation||observed.map!=b.map||
           observed.key!=b.key||observed.epoch!=b.receiptEpoch||observed.param!=param||
           observed.phase!=phase||observed.at==Clock::time_point{}||now<observed.at||
           now-observed.at>std::chrono::milliseconds(1500)||
           evidenceAt>now||now-evidenceAt>std::chrono::milliseconds(1500)||
           (observed.at<evidenceAt?evidenceAt-observed.at:observed.at-evidenceAt)>
               std::chrono::milliseconds(1200)||
           (reaction>=0&&observed.reaction>=0&&observed.reaction!=reaction))continue;
        const auto distance=observed.at<evidenceAt?evidenceAt-observed.at:observed.at-evidenceAt;
        if(distance<=std::chrono::milliseconds(350))closeContacts[closeCount++]=&observed;
        if(!best||distance<bestDistance){best=&observed;bestDistance=distance;}
    }
    if(!best)return {};
    // Once ambiguous, none of these witnesses can authorize a later
    // mutation just because another receipt consumed its neighbor.
    if(closeCount>1)for(size_t i=0;i<closeCount;++i)closeContacts[i]->feedback.receiptStabilityEligible=false;
    auto feedback=best->feedback;
    // A broad timestamp match is useful for presentation, not for a
    // mutation. Never guess among multiple nearby contact observations.
    if(closeCount!=1||bestDistance>std::chrono::milliseconds(350)||
       now-best->at>std::chrono::milliseconds(400))feedback.receiptStabilityEligible=false;
    *best={};
    return feedback;
}
inline impact::Journal<> TakeLocalImpacts(){
    std::lock_guard lock(pvpMutex);return localImpacts.Take();
}
inline bool MatchesLocalImpact(const impact::Event& event,const Binding& b,uintptr_t victim,
                               uintptr_t profile,uintptr_t manager,int32_t map,int64_t now){
    return event.Fresh(now)&&netEnabled.load()&&event.epoch==receiptEpoch.load()&&
        event.epoch==b.receiptEpoch&&event.recipient==victim&&event.recipientProfile==profile&&
        event.manager==manager&&event.manager==b.manager&&event.peer==b.actor&&event.peerProfile==b.profile&&
        event.map==map&&event.map==b.map&&event.slot==b.logicalSlot&&event.generation==b.generation&&event.key==b.key;
}
// Only the frame thread records this after a validated damage receipt
// actually reduced local HP. It is not another damage operation.
struct AppliedPairDamage {
    uintptr_t victim=0,attacker=0,profile=0,manager=0;
    int32_t generation=0,map=0,key=0,sequence=0,pairInstance=0,reaction=-1,reactionSlot=-1,reactionToken=-1;
    uint64_t epoch=0;
    Clock::time_point captured{};
};
inline std::array<AppliedPairDamage,5> appliedPairDamage{};
// Zero-damage observations never replace the original HP witness.
inline std::array<AppliedPairDamage,5> detachedReactions{};
inline std::atomic<unsigned> pairProofNative{0},pairProofDamage{0};
inline std::atomic<unsigned> detachedReactionSeen{0},detachedReactionUsed{0};
inline void RecordAppliedPairDamage(const Binding& b,uintptr_t victim,int seq,int pairInstance,
                                    int reaction,int reactionSlot,int reactionToken,
                                    Clock::time_point captured){
    if(!victim||!b.actor||b.logicalSlot<0||b.logicalSlot>=5||seq<=0)return;
    std::lock_guard lock(pvpMutex);
    if(!netEnabled.load()||b.receiptEpoch!=receiptEpoch.load())return;
    auto& d=appliedPairDamage[size_t(b.logicalSlot)];
    if(d.epoch==b.receiptEpoch&&d.generation==b.generation&&d.attacker==b.actor&&d.sequence>=seq)return;
    d={victim,b.actor,b.profile,b.manager,b.generation,b.map,b.key,seq,pairInstance,reaction,reactionSlot,
        reactionToken,b.receiptEpoch,captured};
}
inline bool FreshDamageIdentity(const AppliedPairDamage& d,const Binding& b,uintptr_t victim,Clock::time_point now){
    return netEnabled.load()&&d.epoch==receiptEpoch.load()&&d.epoch==b.receiptEpoch&&d.victim==victim&&
        d.attacker==b.actor&&d.profile==b.profile&&d.manager==b.manager&&d.generation==b.generation&&
        d.map==b.map&&d.key==b.key&&d.sequence>0&&d.captured!=Clock::time_point{}&&
        now>=d.captured&&now-d.captured<=std::chrono::milliseconds(900);
}
inline bool ExactAppliedWitness(const AppliedPairDamage& d,const Binding& b,uintptr_t victim,Clock::time_point now){
    return FreshDamageIdentity(d,b,victim,now)&&
        animation::pair_clip::SpecialSlot(d.reactionSlot)&&hybrid_animation::CriticalClip(d.reaction)&&d.reactionToken>=0;
}
inline void RecordDetachedReaction(const Binding& b,uintptr_t victim,int seq,int reaction,int slot,
                                   int reactionToken,Clock::time_point captured,Clock::time_point now){
    if(!victim||!b.actor||b.logicalSlot<0||b.logicalSlot>=5||seq<=0||
       !animation::pair_clip::SpecialSlot(slot)||!hybrid_animation::CriticalClip(reaction)||
       reactionToken<0||
       captured==Clock::time_point{}||now<captured||now-captured>std::chrono::milliseconds(900))return;
    std::lock_guard lock(pvpMutex);
    if(!netEnabled.load()||b.receiptEpoch!=receiptEpoch.load())return;
    auto& r=detachedReactions[size_t(b.logicalSlot)];
    if(FreshDamageIdentity(r,b,victim,now)&&r.sequence>=seq)return;
    r={victim,b.actor,b.profile,b.manager,b.generation,b.map,b.key,seq,0,reaction,slot,reactionToken,b.receiptEpoch,captured};
    ++detachedReactionSeen;
}
// Caller owns pvpMutex. Preserve the original damage sequence, timestamp
// and identity. A detached observation is only an animation candidate and
// still has to match the exact locally verified ThrowParam/source track.
inline AppliedPairDamage CorrelatedReaction(const AppliedPairDamage& d,const AppliedPairDamage& r,
                                              const Binding& b,uintptr_t victim,Clock::time_point now){
    if(ExactAppliedWitness(d,b,victim,now))return d;
    if(d.reaction>=0||!FreshDamageIdentity(d,b,victim,now)||!ExactAppliedWitness(r,b,victim,now))return {};
    const auto stamp=[](Clock::time_point at){return std::chrono::duration_cast<std::chrono::milliseconds>(at.time_since_epoch()).count();};
    if(!animation::pair_clip::DetachedReactionCorrelates(d.sequence,r.sequence,stamp(d.captured),stamp(r.captured)))return {};
    auto joined=d;joined.reaction=r.reaction;joined.reactionSlot=r.reactionSlot;joined.reactionToken=r.reactionToken;return joined;
}
inline AppliedPairDamage PeekAppliedReaction(const Binding& b,uintptr_t victim,Clock::time_point now){
    if(!b.actor||!victim||b.logicalSlot<0||b.logicalSlot>=5)return {};
    std::lock_guard lock(pvpMutex);
    const auto index=size_t(b.logicalSlot);
    const auto& contact=incomingContacts[index];
    if(contact.epoch!=b.receiptEpoch||contact.victim!=victim||contact.attacker!=b.actor||
       contact.profile!=b.profile||contact.manager!=b.manager||contact.key!=b.key||
       contact.generation!=b.generation||contact.map!=b.map||
       contact.at==Clock::time_point{}||now<contact.at||now-contact.at>std::chrono::milliseconds(900))return {};
    const auto& reaction=detachedReactions[index];
    return ExactAppliedWitness(reaction,b,victim,now)?reaction:AppliedPairDamage{};
}
inline bool ConsumeAppliedReaction(const Binding& b,uintptr_t victim,Clock::time_point now,int seq,int reaction){
    if(!b.actor||!victim||b.logicalSlot<0||b.logicalSlot>=5)return false;
    std::lock_guard lock(pvpMutex);
    const auto index=size_t(b.logicalSlot);
    auto& d=appliedPairDamage[index];auto& r=detachedReactions[index];
    auto& contact=incomingContacts[index];
    if(contact.epoch!=b.receiptEpoch||contact.victim!=victim||contact.attacker!=b.actor||
       contact.profile!=b.profile||contact.manager!=b.manager||contact.key!=b.key||
       contact.generation!=b.generation||contact.map!=b.map||
       contact.at==Clock::time_point{}||now<contact.at||now-contact.at>std::chrono::milliseconds(900))return false;
    const auto joined=ExactAppliedWitness(r,b,victim,now)?r:AppliedPairDamage{};
    if(!ExactAppliedWitness(joined,b,victim,now)||joined.sequence!=seq||joined.reaction!=reaction)return false;
    // Visual authorization only, backed by a fresh local native contact.
    if(d.reaction<0)++detachedReactionUsed;
    d={};r={};contact={};++pairProofNative;return true;
}
inline void RecordIncomingContact(const Binding& b,uintptr_t victim){
    if(!victim||!b.actor||b.logicalSlot<0||b.logicalSlot>=5)return;
    std::lock_guard lock(pvpMutex);
    if(!netEnabled.load()||b.receiptEpoch!=receiptEpoch.load())return;
    if(++incomingContactSerial==0)++incomingContactSerial;
    incomingContacts[size_t(b.logicalSlot)]={victim,b.actor,b.profile,b.manager,b.generation,b.map,b.key,
        b.receiptEpoch,Clock::now(),incomingContactSerial};
}
// Share the same one-shot contact witness with receipt-backed presentation.
// A newer contact is never consumed by a delayed impact.
inline bool ConsumeImpactPresentation(const impact::Event& event,const Binding& b,uintptr_t victim,
                                      uintptr_t profile,uintptr_t manager,int32_t map,int64_t now){
    if(!event.CanRestorePair()||!MatchesLocalImpact(event,b,victim,profile,manager,map,now))return false;
    std::lock_guard lock(pvpMutex);
    if(!netEnabled.load()||event.epoch!=receiptEpoch.load())return false;
    const auto index=size_t(event.slot);
    auto& c=incomingContacts[index];
    auto& d=appliedPairDamage[index];
    const bool contact=c.victim==victim&&c.attacker==b.actor&&c.profile==b.profile&&c.manager==b.manager&&
       c.key==b.key&&c.generation==b.generation&&c.map==b.map&&c.epoch==event.epoch&&
       c.serial==event.contactSerial&&event.ContactFits(GuardStamp(c.at));
    const bool receipt=event.receiptSequence>0&&event.pairInstance>0&&
       FreshDamageIdentity(d,b,victim,Clock::now())&&d.sequence==event.receiptSequence&&
       d.pairInstance==event.pairInstance;
    if(!contact&&!receipt)return false;
    if(contact)c={};
    d={};detachedReactions[index]={};++pairProofNative;
    return true;
}
// Contact-backed presentation proof requires a one-shot local witness.
// Explicit visual-only entry proof is a separate policy, never combat authority.
inline bool ConsumeIncomingPairProof(const Binding& b,uintptr_t victim,Clock::time_point now,
                                    int occurrence,int64_t entryAt,int recipient,int alternate=-1){
    if(!victim||!b.actor||b.logicalSlot<0||b.logicalSlot>=5)return false;
    std::lock_guard lock(pvpMutex);
    const auto epoch=receiptEpoch.load();
    if(!netEnabled.load()||b.receiptEpoch!=epoch)return false;
    auto& c=incomingContacts[size_t(b.logicalSlot)];
    auto& d=appliedPairDamage[size_t(b.logicalSlot)];
    const bool native=c.epoch==epoch&&c.victim==victim&&c.attacker==b.actor&&c.profile==b.profile&&
        c.manager==b.manager&&c.key==b.key&&c.generation==b.generation&&c.map==b.map&&c.at!=Clock::time_point{}&&
        animation::pair_clip::ContactFitsEntry(GuardStamp(now),entryAt,GuardStamp(c.at));
    // Network receipts cannot independently establish native contact.
    (void)alternate;
    if(!native||occurrence<=0||recipient<0||recipient>0xffffff)return false;
    ++pairProofNative;c={};d={};detachedReactions[size_t(b.logicalSlot)]={};
    return true;
}
inline std::atomic<unsigned> pvpQueued{0},pvpApplied{0},pvpDiscarded{0};
inline std::atomic<unsigned> pvpDuplicates{0},pvpDeferred{0};
inline std::atomic<unsigned> pvpReactionsSent{0},pvpReactionsSeen{0},pvpReactionsMatched{0};
inline std::atomic<int> pvpLastReaction{-1};
inline std::atomic<unsigned> pairEvidenceSent{0},pairEvidenceReceived{0},pairEvidenceMatched{0},pairDeferred{0};
inline std::atomic<int> pairEvidenceLast{-1};
constexpr bool ValidPvpStability(int32_t before,int32_t after){
    return (before==kUnknownPvpStability&&after==kUnknownPvpStability)||
        (before>=-50&&before<=10000000&&after>=-50&&after<=10000000);
}
// Caller holds pvpMutex. Both the native contact hook and frame sampler
// publish into the same occurrence stream.
inline uint32_t RecordPvpLocked(const Binding& b,int32_t before,int32_t after,animation::CriticalObservation reaction,
                      animation::PairEvidence pair={},int32_t pairInstance=0,int32_t impactValue=0,
                      int32_t stabilityBefore=kUnknownPvpStability,int32_t stabilityAfter=kUnknownPvpStability,
                      int32_t reactionToken=-1,
                      int32_t presentationStages=0,int32_t damageValue=0){
    if(!netEnabled.load()||b.receiptEpoch!=receiptEpoch.load()||pvpSequence>=0x7fffffffu)return false;
    const bool validReaction=pair.Valid()?reaction.PairValid():reaction.Valid();
    const int id=validReaction?reaction.id:-1,slot=validReaction?reaction.slot:-1;
    // Optional animation metadata must never invalidate an otherwise valid
    // HP receipt. Only export an actual nonnegative track token.
    if(!validReaction||reactionToken<-1)reactionToken=-1;
    if(!ValidPvpStability(stabilityBefore,stabilityAfter))
        stabilityBefore=stabilityAfter=kUnknownPvpStability;
    if(before<0||before>10000000||after<0||after>before||b.map<=0||
       b.logicalSlot<0||b.logicalSlot>=5||b.generation<=0||
       damageValue<0||damageValue>10000000||
       impactValue<0||impactValue>10000000||!ValidPvpStability(stabilityBefore,stabilityAfter)||
       presentationStages<0||presentationStages>7||
       (reactionToken<-1)||(reactionToken>=0&&!validReaction)||
       (!animation::PairFields(damageValue,id,slot,pair)&&
        !(damageValue==0&&id==-1&&slot==-1&&impactValue>0&&pair.Empty()))||
       (damageValue==0&&before>0&&after>0&&after!=before))return false;
    if(pair.Valid()){
        if(pairInstance==0)pairInstance=int32_t(pvpSequence+1);
        if(pairInstance<0||pairInstance>int32_t(pvpSequence+1))return 0;
    }else if(pairInstance!=0)return 0;
    if(reactionToken<0&&validReaction&&reaction.token>=0)reactionToken=reaction.token;
    const HitReceipt row{int32_t(pvpSequence+1),b.map,b.logicalSlot,b.generation,damageValue,0,0};
    ++pvpSequence;
    auto& entry=pvpReceipts[(pvpSequence-1)%kReceiptLimit];
    entry={};entry.values=row;entry.at=Clock::now();entry.reaction=id;entry.reactionSlot=slot;
    entry.pair=pair;entry.pairInstance=pairInstance;entry.impact=impactValue;
    entry.stabilityBefore=stabilityBefore;entry.stabilityAfter=stabilityAfter;entry.reactionToken=reactionToken;
    entry.presentationStages=presentationStages;
    if(id>=0)++pvpReactionsSent;
    if(pair.Valid())++pairEvidenceSent;
    return pvpSequence;
}
inline uint32_t RecordPvp(const Binding& b,int32_t before,int32_t after,animation::CriticalObservation reaction,
                      animation::PairEvidence pair={},int32_t pairInstance=0,int32_t impactValue=0,
                      int32_t stabilityBefore=kUnknownPvpStability,int32_t stabilityAfter=kUnknownPvpStability,
                      int32_t reactionToken=-1,
                      int32_t presentationStages=0,int32_t damageValue=0){
    std::lock_guard lock(pvpMutex);
    return RecordPvpLocked(b,before,after,reaction,pair,pairInstance,impactValue,
                           stabilityBefore,stabilityAfter,reactionToken,presentationStages,damageValue);
}
struct PairPublication {
    uintptr_t local=0,actor=0,profile=0,manager=0;
    int32_t generation=0,map=0,key=0,instance=0;
    std::array<int32_t,3> damageSequences{};
    animation::pair_alignment::Transform initialVictimPose{};
    bool hasInitialVictimPose=false;
    int32_t alignmentFrame=0;
    int64_t lastAlignmentPublishAt=-1;
    uint64_t epoch=0;
    animation::PairEvidence phase{};
    std::array<animation::PairEvidence,2> phaseEvidence{};
    std::array<int,2> reactionTokens{-1,-1};
    bool Matches(const Binding& b,uintptr_t owner)const{
        return local==owner&&actor==b.actor&&profile==b.profile&&manager==b.manager&&
            generation==b.generation&&map==b.map&&key==b.key&&epoch==b.receiptEpoch;
    }
};
inline std::array<PairPublication,5> pairPublications{};
// Snapshot the occurrence BEFORE a possible new native entry. A nested
// callback may publish its own evidence before the outer process returns.
inline int32_t PairInstanceSnapshot(const Binding& b,uintptr_t local){
    if(!local||b.logicalSlot<0||b.logicalSlot>=5)return 0;
    std::lock_guard lock(pvpMutex);
    const auto& state=pairPublications[size_t(b.logicalSlot)];
    return state.Matches(b,local)?state.instance:0;
}
inline int32_t CurrentPairInstance(const Binding& b,uintptr_t local,animation::PairEvidence observed){
    if(!local||!observed.Valid()||b.logicalSlot<0||b.logicalSlot>=5)return 0;
    std::lock_guard lock(pvpMutex);
    const auto& state=pairPublications[size_t(b.logicalSlot)];
    return state.Matches(b,local)&&state.phase==observed&&state.instance>0?state.instance:0;
}
inline bool PairDamagePublished(const Binding& b,uintptr_t local,int32_t instance,int32_t phase){
    if(!local||instance<=0||phase<0||phase>=3||b.logicalSlot<0||b.logicalSlot>=5)return false;
    std::lock_guard lock(pvpMutex);
    const auto& state=pairPublications[size_t(b.logicalSlot)];
    return state.Matches(b,local)&&state.instance==instance&&state.damageSequences[size_t(phase)]>0;
}
inline void MarkPairDamagePublished(const Binding& b,uintptr_t local,int32_t instance,int32_t phase,int32_t sequence){
    if(!local||instance<=0||phase<0||phase>=3||sequence<=0||b.logicalSlot<0||b.logicalSlot>=5)return;
    std::lock_guard lock(pvpMutex);
    auto& state=pairPublications[size_t(b.logicalSlot)];
    auto& damageSequence=state.damageSequences[size_t(phase)];
    if(state.Matches(b,local)&&state.instance==instance&&damageSequence==0)damageSequence=sequence;
}
inline std::atomic<unsigned> pairHookEvidence{0},pairFrameEvidence{0},pairReactionEvidence{0},pairContinuationEvidence{0};
// The entry may occur and transition inside one native frame. This single
// publisher preserves its sequence across both observation paths.
inline bool PublishPair(const Binding& b,uintptr_t local,int32_t hp,animation::PairEvidence evidence,
                        animation::CriticalObservation reaction={},bool fromHook=false,bool newOccurrence=false,int reactionPhase=-1,
                        const animation::pair_alignment::Transform* initialVictimPose=nullptr,int32_t replaceOnlyInstance=-1){
    if(!local||!b.actor||b.logicalSlot<0||b.logicalSlot>=5)return false;
    std::lock_guard lock(pvpMutex);
    if(!netEnabled.load()||b.receiptEpoch!=receiptEpoch.load())return false;
    auto& state=pairPublications[size_t(b.logicalSlot)];
    if(!state.Matches(b,local)){
        state={};state.local=local;state.actor=b.actor;state.profile=b.profile;state.manager=b.manager;
        state.generation=b.generation;state.map=b.map;state.key=b.key;state.epoch=b.receiptEpoch;
    }
    const auto clearOccurrence=[&](){state.phase={};state.phaseEvidence={};state.instance=0;
        state.damageSequences.fill(0);state.reactionTokens.fill(-1);
        state.initialVictimPose={};state.hasInitialVictimPose=false;
        state.alignmentFrame=0;state.lastAlignmentPublishAt=-1;};
    if(!evidence.Valid()){
        if(!fromHook&&state.instance>0&&state.alignmentFrame>0&&
           state.alignmentFrame<animation::pair_alignment::kWindowFrames&&state.hasInitialVictimPose&&
           state.phase.Valid()&&animation::pair_clip::ActiveFromInitiator(state.phase)){
            const auto seq=RecordPvpLocked(b,hp,hp,{},state.phase,state.instance);
            if(seq){
                auto& receipt=pvpReceipts[(seq-1)%kReceiptLimit];
                if(receipt.values[0]==int32_t(seq)&&receipt.pairInstance==state.instance){
                    receipt.initialVictimPose=state.initialVictimPose;
                    receipt.hasInitialVictimPose=true;
                    receipt.alignmentFrame=animation::pair_alignment::kWindowFrames;
                }
            }
        }
        clearOccurrence();return false;
    }
    const bool entry=evidence.Local()==1&&evidence.Remote()==2;
    const bool priorEntry=state.phase.Local()==1&&state.phase.Remote()==2;
    const bool replace=PairResetRequested(newOccurrence,replaceOnlyInstance,state.instance);
    if(replace||evidence.param!=state.phase.param||(entry&&!priorEntry)){
        clearOccurrence();
    }
    // The hook may observe reciprocal entry before native alignment advances.
    // Only the frame publisher starts the stream and captures the evolving victim pose.
    const bool sameOccurrence=state.instance>0&&state.phase.param==evidence.param;
    const bool alignmentWindow=!fromHook&&(entry||
        (sameOccurrence&&state.alignmentFrame<animation::pair_alignment::kWindowFrames&&
         animation::pair_clip::ActiveFromInitiator(evidence)));
    bool publishAlignment=false;
    const int64_t alignmentStamp=GuardStamp(Clock::now());
    if(alignmentWindow&&state.alignmentFrame<animation::pair_alignment::kWindowFrames){
        ++state.alignmentFrame;
        animation::pair_alignment::Transform captured{};
        bool valid=false;
        if(initialVictimPose){captured=*initialVictimPose;valid=captured.Valid();}
        else{
            Heap heap;const auto component=Component(heap,b.actor);
            if(component){
                const auto transform=heap.Read<uintptr_t>(component+0x20);
                if(heap.Contains(transform,0x20)){
                    const auto rotation=heap.Read<std::array<float,4>>(transform);
                    const auto position=heap.Read<std::array<float,4>>(transform+0x10);
                    captured.position={position[0],position[1],position[2]};captured.yaw=rotation[1];
                    valid=captured.Valid()&&Component(heap,b.actor)==component&&heap.Read<uintptr_t>(component+0x20)==transform;
                }
            }
        }
        if(valid){state.initialVictimPose=captured;state.hasInitialVictimPose=true;}
        publishAlignment=state.hasInitialVictimPose&&
            (state.alignmentFrame==1||state.lastAlignmentPublishAt<0||
             alignmentStamp-state.lastAlignmentPublishAt>=animation::pair_alignment::kPublishIntervalMs||
             state.alignmentFrame==animation::pair_alignment::kWindowFrames);
        if(publishAlignment)state.lastAlignmentPublishAt=alignmentStamp;
    }
    if(animation::pair_clip::ActiveFromInitiator(evidence))state.phaseEvidence[entry?0:1]=evidence;
    const bool newPhase=!(state.phase==evidence)||state.instance==0;
    const bool newReaction=animation::pair_clip::ActiveFromInitiator(evidence)&&
        reactionPhase>=0&&reactionPhase<=1&&state.phaseEvidence[size_t(reactionPhase)].Valid()&&
        reaction.PairValid()&&state.reactionTokens[size_t(reactionPhase)]<0;
    bool published=false;
    uint32_t phaseSequence=0;
    if(newPhase){
        phaseSequence=RecordPvpLocked(b,hp,hp,{},evidence,state.instance);
        if(!phaseSequence)return false;
        if(state.instance==0)state.instance=int32_t(phaseSequence);
        state.phase=evidence;published=true;
        if(fromHook)++pairHookEvidence;else ++pairFrameEvidence;
    }
    // Keep the actual phase observation associated with its recipient
    // track, even if a delayed phase-0 track resolves during native 3/4.
    // Phase-only receipts stay separate for older clients and packet loss.
    const auto reactionSeq=newReaction?RecordPvpLocked(b,hp,hp,reaction,state.phaseEvidence[size_t(reactionPhase)],state.instance):0;
    if(reactionSeq){
        state.reactionTokens[size_t(reactionPhase)]=reaction.token;++pairReactionEvidence;published=true;
        if(reactionPhase==1)++pairContinuationEvidence;
    }
    if(publishAlignment&&state.instance>0&&state.hasInitialVictimPose){
        uint32_t seq=phaseSequence;
        if(!seq)seq=RecordPvpLocked(b,hp,hp,{},evidence,state.instance);
        if(seq){
            auto& receipt=pvpReceipts[(seq-1)%kReceiptLimit];
            if(receipt.values[0]==int32_t(seq)&&receipt.pairInstance==state.instance){
                receipt.initialVictimPose=state.initialVictimPose;
                receipt.hasInitialVictimPose=true;
                receipt.alignmentFrame=state.alignmentFrame;
                published=true;
            }
        }
    }
    return published;
}
inline std::vector<int32_t> PvpReceipts(bool includeAlignment=false){
    std::lock_guard lock(pvpMutex);std::vector<int32_t> out;
    if(!netEnabled.load())return out;
    const auto now=Clock::now();
    const uint32_t first=pvpSequence>kReceiptLimit?pvpSequence-uint32_t(kReceiptLimit)+1:1;
    for(uint32_t seq=first;seq<=pvpSequence;++seq){
        const auto& item=pvpReceipts[(seq-1)%kReceiptLimit];
        if(item.values[0]!=int32_t(seq))continue;
        auto v=item.values;
        const auto age=std::chrono::duration_cast<std::chrono::milliseconds>(now-item.at).count();
        if(age<0||age>1500)continue;
        v[6]=int32_t(age);out.insert(out.end(),v.begin(),v.end());
        out.push_back(item.reaction);out.push_back(item.reactionSlot);
        out.push_back(item.pair.param);out.push_back(item.pair.states);out.push_back(item.pairInstance);
        out.push_back(item.impact);out.push_back(item.stabilityBefore);out.push_back(item.stabilityAfter);
        out.push_back(item.reactionToken);out.push_back(item.presentationStages);
        if(includeAlignment){
            const bool valid=item.hasInitialVictimPose&&item.initialVictimPose.Valid();
            out.push_back(valid?1:0);
            for(float v:item.initialVictimPose.position)out.push_back(valid?int32_t(std::lround(v*1000.f)):0);
            out.push_back(valid?int32_t(std::lround(item.initialVictimPose.yaw*1000.f)):0);
            out.push_back(item.alignmentFrame);
        }
    }
    return out;
}
inline bool QueuePvp(int32_t slot,int32_t gen,int32_t map,int32_t damage,int32_t reaction,int32_t reactionSlot,
                     animation::PairEvidence pair,int32_t age,int32_t sequence,int32_t pairInstance,
                     int32_t impactValue,int32_t stabilityBefore,int32_t stabilityAfter,int32_t reactionToken,
                     int32_t presentationStages,const std::string& participant,const std::string& session,
                     const animation::pair_alignment::Transform* initialVictimPose=nullptr,
                     int32_t alignmentFrame=0){
    if(!netEnabled.load()||slot<0||slot>=5||gen<=0||map<=0||age<0||age>1500||
       participant.empty()||participant.size()>64||session.size()!=36||
       (!animation::PairFields(damage,reaction,reactionSlot,pair)&&
        !(damage==0&&reaction==-1&&reactionSlot==-1&&impactValue>0&&pair.Empty()))||sequence<=0||
       impactValue<0||impactValue>10000000||!ValidPvpStability(stabilityBefore,stabilityAfter)||reactionToken<-1||
       presentationStages<0||presentationStages>7||alignmentFrame<0||
       alignmentFrame>animation::pair_alignment::kWindowFrames||
       (alignmentFrame>0&&(!pair.Valid()||!animation::pair_clip::ActiveFromInitiator(pair)||
           damage!=0||!initialVictimPose||!initialVictimPose->Valid()))||
       (reactionToken>=0&&reaction<0)||
       (pair.Valid()?(pairInstance<=0||pairInstance>sequence||age>1500):pairInstance!=0))return false;
    std::lock_guard lock(pvpMutex);
    if(!netEnabled.load()||pvpPending.size()>=32)return false;
    const auto epoch=receiptEpoch.load();
    const auto now=Clock::now(),evidenceAt=now-std::chrono::milliseconds(age);
    PvpPending pending{slot,gen,map,damage,reaction,reactionSlot,pair,evidenceAt,evidenceAt};
    pending.sequence=sequence;pending.pairInstance=pairInstance;pending.impact=impactValue;
    pending.stabilityBefore=stabilityBefore;pending.stabilityAfter=stabilityAfter;
    pending.reactionToken=reactionToken;pending.presentationStages=presentationStages;
    pending.participant=participant;pending.session=session;pending.epoch=epoch;
    pending.alignmentFrame=alignmentFrame;
    if(initialVictimPose&&initialVictimPose->Valid()&&
       ((alignmentFrame>0&&animation::pair_clip::ActiveFromInitiator(pair))||
        (alignmentFrame==0&&pair.Valid()&&pair.Local()==1&&pair.Remote()==2))){
        pending.initialVictimPose=*initialVictimPose;pending.hasInitialVictimPose=true;
    }
    if(std::any_of(pvpSeen.begin(),pvpSeen.end(),[&](const PvpSeenEntry& prior){
           return SamePvpIdentity(prior,pending);
       })){
        ++pvpDuplicates;return false;
    }
    // A paired clip can contain multiple legitimate damage contacts in
    // the same phase (for example, the two backstab impacts). Sequence and
    // full receipt identity above already reject retransmissions; do not
    // collapse distinct sequences into one phase-wide damage event.
    const int32_t pairPhase=PvpPairPhase(pair);
    size_t seenIndex=pvpSeen.size();
    for(size_t offset=0;offset<pvpSeen.size();++offset){
        const size_t index=(pvpSeenCursor+offset)%pvpSeen.size();
        if(pvpSeen[index].state==PvpReceiptState::Empty||
           pvpSeen[index].state!=PvpReceiptState::Pending){seenIndex=index;break;}
    }
    if(seenIndex==pvpSeen.size())return false;
    // Preserve the original capture age for damage and visual evidence.
    // Retransmission must not renew the receipt lifetime.
    pvpPending.push_back(std::move(pending));
    pvpSeen[seenIndex]={slot,gen,map,sequence,pairInstance,pairPhase,damage,participant,session,epoch,
        PvpReceiptState::Pending};
    pvpSeenCursor=(seenIndex+1)%pvpSeen.size();
    ++pvpQueued;return true;
}
inline std::vector<PvpPending> TakePvp(){
    std::lock_guard lock(pvpMutex);std::vector<PvpPending> out;out.swap(pvpPending);return out;
}
// Retain visual evidence briefly when a registered peer has not bound yet.
// Positive damage has its own bounded retry path below.
inline bool DeferPair(const PvpPending& hit,Clock::time_point now){
    const bool visualOnly=hit.damage==0&&(hit.impact>0||hit.pair.Valid()||
        (hit.reaction>=0&&animation::ReactionFields(hit.reaction,hit.reactionSlot)));
    if(!visualOnly||now<hit.at||now-hit.at>std::chrono::milliseconds(1500))return false;
    std::lock_guard lock(pvpMutex);
    if(!netEnabled.load()||hit.epoch!=receiptEpoch.load()||pvpPending.size()>=32)return false;
    pvpPending.push_back(hit);++pairDeferred;return true;
}
inline bool DeferDamage(const PvpPending& hit,Clock::time_point now){
    if(hit.damage<=0||now<hit.at||now-hit.at>std::chrono::milliseconds(1500))return false;
    std::lock_guard lock(pvpMutex);
    if(!netEnabled.load()||hit.epoch!=receiptEpoch.load()||pvpPending.size()>=32)return false;
    pvpPending.push_back(hit);++pvpDeferred;return true;
}
inline void ClearPvp(){std::lock_guard lock(pvpMutex);pvpReceipts={};pvpPending.clear();pvpSeen={};pvpSeenCursor=0;
    localImpacts.Clear();incomingContacts={};appliedPairDamage={};detachedReactions={};pairPublications={};
    pvpPresentations={};pvpPresentationCursor=0;}
inline void ClearReceipts(){std::lock_guard lock(receiptMutex);++receiptEpoch;receipts={};}
// Offline diagnostics have their own lifecycle. Network resets must never
// clear the local mirror or require a P2P room for its native combat path.
inline Binding offlineTarget{};
inline std::atomic<unsigned> offlineSamples{0},offlineDurUsed{0};
inline std::atomic<bool> offlineBound{false};
inline void SuspendOffline(){
    std::lock_guard lock(combatMutex);offlineTarget={};offlineBound=false;
}
inline void BindOffline(uintptr_t actor,uintptr_t profile,const Packet& packet,Clock::time_point at,
                        uintptr_t manager,std::size_t slot,invasion::Role role,int32_t key){
    std::lock_guard lock(combatMutex);
    offlineTarget={actor,profile,packet,at,key,manager,slot,-1,0,0,0,role};offlineBound=actor!=0&&profile!=0&&manager!=0&&slot>0;
    ++offlineSamples;
}
inline std::atomic<unsigned> hooks{0},statReads{0},statWrites{0},durReads{0},durUsed{0},durMisses{0};
inline std::atomic<unsigned> balanceSamples{0},resourceSamples{0},balanceMirrors{0},resourceMirrors{0},stateSyncHeld{0};
inline void CaptureCombatState(const Runtime&,const Heap&,uintptr_t,uintptr_t,Packet&);
inline void MirrorCombatState(const Runtime& rt,const Heap& heap,const Binding& b){
    using namespace state_sync;
    const auto elapsed=std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now()-b.at).count();
    Balance balance{};Resource resource{};
    const bool hasBalance=GetBalance(b.packet,elapsed,balance),hasResource=GetResource(b.packet,elapsed,resource);
    // A resource-only record cannot establish that the source is outside
    // paired or critical presentation. Retain it for diagnostics only.
    if(!hasBalance)return;
    const auto live=ReadLivePlayerTable(rt,heap);
    if(!netEnabled.load()||b.receiptEpoch!=receiptEpoch.load()||b.generation<=0||b.map<=0||
       !invasion::SessionRole(int32_t(b.role))||!live||b.manager!=live.manager||
       !heap.Contains(live.manager,0x548)||heap.Read<int32_t>(live.manager+0x544)!=0||
       b.slot<1||b.slot>=6||heap.Read<uintptr_t>(live.entries+b.slot*0x38)!=b.actor||
       !RegisteredMimic(rt,heap,live,b.actor,b.profile,b.key)||heap.Read<int32_t>(b.actor+0x388)<=0)return;
    // Do not override a native reaction or paired state. Source flags are
    // evidence only; never write native protection/control flags from a peer.
    if(balance.Has(Paired)||balance.critical>=0||
       animation::native_pair::ReadNode(heap,b.actor).address||
       animation::ReadActiveCritical(heap,b.actor).Valid()){
        ++stateSyncHeld;return;
    }
    const auto hpFlags=heap.Read<uint32_t>(b.actor+0x4b0);
    if(!balance.Has(StabilityLocked)&&!(hpFlags&(1u<<10))){
        const std::array<int32_t,2> values{balance.current,balance.maximum};
        const auto before=heap.Read<std::array<int32_t,2>>(b.actor+0x398);
        if(ValidBalance({before[0],before[1],0,-1})&&before!=values){
            Write(b.actor+0x398,values);
            ++balanceMirrors;
        }
    }
    // The secondary resource pair is the one used by the existing native
    // rest recovery path. Keep it separate from HP and equilibrium.
    if(hasResource){
        const std::array<int32_t,2> values{resource.current,resource.maximum};
        const auto before=heap.Read<std::array<int32_t,2>>(b.actor+0x390);
        if(ValidResource({before[0],before[1]})&&before!=values){
            Write(b.actor+0x390,values);
            ++resourceMirrors;
        }
    }
}
inline void Reset(){std::lock_guard lock(combatMutex);targets={};attackGuards={};ClearParryTracesLocked();ClearReceipts();ClearPvp();}
inline void Suspend(std::size_t index){
    std::lock_guard lock(combatMutex);
    if(index<targets.size()){
        targets[index]={};ClearParryTraceLocked(index);
        for(auto& w:attackGuards[index].layers)w.Stop(guard::Verdict::NoAction);
        std::lock_guard contactLock(pvpMutex);localImpacts.RemoveSlot(int32_t(index));incomingContacts[index]={};
        appliedPairDamage[index]={};detachedReactions[index]={};pairPublications[index]={};
        for(auto& observed:pvpPresentations)if(observed.slot==int32_t(index))observed={};
    }
}
inline void Bind(std::size_t index,uintptr_t actor,uintptr_t profile,const Packet& packet,Clock::time_point at,
                 int32_t key,uintptr_t manager,std::size_t slot,int32_t generation,int32_t map,invasion::Role role,
                 const animation::NetState* state=nullptr,const Heap* heap=nullptr,const animation::NetHints* hints=nullptr,
                 const network_animation::ActionBatch* actions=nullptr){
    std::lock_guard lock(combatMutex);
    if(index>=targets.size())return;
    const Binding next{actor,profile,packet,at,key,manager,slot,int32_t(index),generation,map,receiptEpoch.load(),role};
    auto& g=attackGuards[index];
    if(!SameBinding(next,g.identity)){g={};g.identity=next;}
    const bool newIdentity=!SameBinding(next,targets[index]);
    const bool newSample=newIdentity||at>targets[index].at;
    if(newIdentity)ClearParryTraceLocked(index);
    targets[index]=next;
    if(!state||!heap){g={};return;}
    // Apply once per fresh source sample, not every rendered frame.
    if(newSample&&(*state)[0]==map&&(*state)[1]>0)MirrorCombatState(GetRuntime(),*heap,next);
    const auto now=GuardStamp(Clock::now()),sampled=GuardStamp(at);
    const auto component=Component(*heap,actor);
    for(int layer=0;layer<2;++layer){
        auto& w=g.layers[size_t(layer)];
        auto source=guard::ReadSource(*state,layer);
        if(actions&&hints&&source.token<=0){
            const auto equip=heap->Read<uintptr_t>(actor+0x7d8);
            const int grip=heap->Contains(equip,0x80)?heap->Read<int32_t>(equip+8):-1;
            const auto recovered=guard::RecoverSource(*state,layer,*actions,grip,(*hints)[0],now-sampled,w.source);
            if(recovered.Active())source=recovered;
        }
        const int slot=source.slot>=0?source.slot:w.source.slot;
        if(source.request<0&&slot>=0&&slot<29)source.request=(*state)[8+slot];
        const bool rawLoop=hints&&network_animation::ExplicitSlotRepeat((*hints)[0],slot);
        w.ObserveSource(source,sampled,now,rawLoop);
        // Watch the actual clock even in frames with no contact.
        if(w.source.token>0&&!w.closed)w.Check(GuardTrack(*heap,component,w.source.slot),now);
    }
}
inline Stats ReadStats(const Heap& heap,uintptr_t profile){
    Stats v{};for(std::size_t i=0;i<v.size();++i)v[i]=heap.Read<int32_t>(profile+kStatOffsets[i]);return v;
}
inline void WriteStats(uintptr_t profile,const Stats& v){
    for(std::size_t i=0;i<v.size();++i)Write(profile+kStatOffsets[i],v[i]);
}
inline Packet ReadLocal(const Runtime& rt,const Heap& heap,uintptr_t actor,uintptr_t profile){
    Packet packet{};
    if(!heap.Contains(actor,0x510)||!heap.Contains(profile,0x640)||heap.Read<uintptr_t>(actor+0x508)!=profile)return packet;
    if(PutStats(packet,ReadStats(heap,profile)))++statReads;
    if(netEnabled.load())CaptureCombatState(rt,heap,actor,profile,packet);
    const auto equip=profile+0x260;
    if(!TextTarget(rt,rt.main.Addr(kWeaponId)))return packet;
    for(std::size_t slot=0;slot<kSlots;++slot){
        // Mirrors the native 0x254c78 memory walk, but checks every link.
        const int32_t index=heap.Read<int32_t>(equip+0x24+4*slot);
        const int32_t last=heap.Read<int32_t>(equip+0x188);
        if(index<0||last<0||index>last||index>100000)continue;
        const int32_t split=heap.Read<int32_t>(equip+0x148);
        const auto inventory=heap.Read<uintptr_t>(equip+0x158+(split<=index?8:0));
        if(!heap.Contains(inventory,0x1c,4))continue;
        const auto entry=inventory+std::size_t(index)*0x1c;
        if(!heap.Contains(entry,0x1c,4))continue;
        const auto durability=heap.Read<int32_t>(entry+0x14);
        const auto weapon=Call<int32_t>(rt,kWeaponId,equip,uint32_t(slot));
        if(PutDurability(packet,slot,weapon,durability))++durReads;
    }
    if(heap.Read<uintptr_t>(actor+0x508)!=profile)return {};
    return packet;
}
inline int32_t DurabilityHook(uintptr_t inventory,int32_t slot){
    const auto& rt=GetRuntime();
    const auto original=[&]{return Call<int32_t>(rt,kNativeDurability,inventory,slot);};
    if(slot<0||slot>=int32_t(kSlots))return original();
    if(!netEnabled.load()&&!offlineBound.load())return original();
    Binding b{};bool localMirror=false;
    {
        std::lock_guard lock(combatMutex);
        {
            if(offlineTarget.profile&&offlineTarget.profile+0x260==inventory&&hasInstance.load()){
                b=offlineTarget;localMirror=true;
            }else if(netEnabled.load())for(const auto& candidate:targets)
                if(candidate.profile&&candidate.profile+0x260==inventory){b=candidate;break;}
        }
    }
    if(!b.actor)return original();
    Heap heap;
    const auto live=ReadLivePlayerTable(rt,heap);
    if(!live||b.manager!=live.manager||b.slot<1||b.slot>=6||
       heap.Read<uintptr_t>(live.entries+b.slot*0x38)!=b.actor||
       !RegisteredMimic(rt,heap,live,b.actor,b.profile,b.key)||
       inventory==live.profile+0x260||
       !heap.Contains(b.actor,0x510)||!heap.Contains(b.profile,0x640)||
       heap.Read<uintptr_t>(b.actor+0x508)!=b.profile||
       heap.Read<int32_t>(b.actor+0x500)!=b.key)return original();
    auto elapsed=std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now()-b.at).count();
    const auto weapon=Call<int32_t>(rt,kWeaponId,inventory,uint32_t(slot));
    int32_t value=0;
    if(b.at==Clock::time_point{}||elapsed<0||elapsed>kMaxAge||
       !GetDurability(b.packet,std::size_t(slot),weapon,value)){
        ++durMisses;return original();
    }
    ++durUsed;if(localMirror)++offlineDurUsed;
    // Return the owner's real durability instead of the zero produced by
    // the imported profile's missing inventory index. Native calculation
    // (scaling, requirements, motion values and defence) is unchanged.
    return value;
}
inline uint64_t FindNativeCall(const Runtime& rt,uint64_t begin,uint64_t end,uint64_t target){
    uint64_t found=0;unsigned count=0;
    for(uint64_t pc=begin;pc<end;pc+=4){
        if(!TextTarget(rt,rt.main.Addr(pc)))return 0;
        uint32_t op=0;std::memcpy(&op,reinterpret_cast<const void*>(rt.main.Addr(pc)),4);
        const uint32_t expected=0x94000000u|(uint32_t((int64_t(target)-int64_t(pc))/4)&0x03ffffffu);
        if(op==expected){found=pc;++count;}
    }
    return count==1?found:0;
}
} // namespace dsr::player_mimic::combat
#include "runtime/mimic_combat_authority.h"
namespace dsr::player_mimic::combat {
inline void CaptureCombatState(const Runtime& rt,const Heap& heap,uintptr_t actor,uintptr_t profile,Packet& packet){
    using namespace state_sync;
    const auto live=ReadLivePlayerTable(rt,heap);
    if(!live||live.local!=actor||live.profile!=profile||
       !heap.Contains(live.manager,0x548)||heap.Read<int32_t>(live.manager+0x544)!=0||
       heap.Read<int32_t>(actor+0x388)<=0)return;
    const auto hpFlags=heap.Read<uint32_t>(actor+0x4b0);
    Balance balance{heap.Read<int32_t>(actor+0x398),heap.Read<int32_t>(actor+0x39c),0,-1};
    if(hpFlags&(1u<<10))balance.flags|=StabilityLocked;
    if(animation::native_pair::ReadNode(heap,actor).address)balance.flags|=Paired;
    if(Controller(heap,actor)){
        uint32_t targetFlags=0;std::memcpy(&targetFlags,reinterpret_cast<const void*>(actor+0x275),4);
        uint8_t worldFlags=0;std::memcpy(&worldFlags,reinterpret_cast<const void*>(rt.main.Addr(0x22cf662)),1);
        balance.flags|=ProtectionKnown;
        if(authority::LocalHpProtected(rt,heap,actor,nullptr,hpFlags,targetFlags,worldFlags))balance.flags|=Protected;
        const auto observed=animation::ReadActiveCritical(heap,actor);
        if(observed.Valid())balance.critical=observed.id;
    }
    const Resource resource{heap.Read<int32_t>(actor+0x390),heap.Read<int32_t>(actor+0x394)};
    if(PutBalance(packet,balance))++balanceSamples;
    if(PutResource(packet,resource))++resourceSamples;
}
inline std::string CombatStateReport(){
    using namespace state_sync;
    std::string report="\nEstado combate · equilíbrio amostras "+std::to_string(balanceSamples.load())+
        " / escritas "+std::to_string(balanceMirrors.load())+
        " · recurso 2 amostras "+std::to_string(resourceSamples.load())+
        " / escritas "+std::to_string(resourceMirrors.load())+
        " · reação/par preservado "+std::to_string(stateSyncHeld.load());
    std::lock_guard lock(combatMutex);
    const auto now=Clock::now();
    for(size_t i=0;i<targets.size();++i){
        const auto& b=targets[i];
        if(!b.actor||b.receiptEpoch!=receiptEpoch.load())continue;
        const auto age=std::chrono::duration_cast<std::chrono::milliseconds>(now-b.at).count();
        Balance balance{};Resource resource{};
        const bool hasBalance=GetBalance(b.packet,age,balance),hasResource=GetResource(b.packet,age,resource);
        if(!hasBalance&&!hasResource)continue;
        report+="\nMimic "+std::to_string(i)+" · ";
        if(hasBalance){
            report+="equilíbrio "+std::to_string(balance.current)+"/"+std::to_string(balance.maximum)+
                " · "+(balance.Has(ProtectionKnown)?(balance.Unprotected()?std::string("sem proteção HP"):std::string("protegido")):std::string("proteção desconhecida"))+
                " · reação "+std::to_string(balance.critical)+
                " · stagger candidato "+(balance.StaggerCandidate()?"sim":"não")+
                " · par "+(balance.Has(Paired)?"sim":"não")+
                " · equilíbrio bloqueado "+(balance.Has(StabilityLocked)?"sim":"não");
        }
        if(hasResource)report+=" · recurso 2 "+std::to_string(resource.current)+"/"+std::to_string(resource.maximum);
    }
    return report;
}
inline void Install(Runtime& rt){
    authority::Install(rt);
    if(!TextTarget(rt,rt.main.Addr(kNativeDurability))||!TextTarget(rt,rt.main.Addr(kWeaponId)))return;
    // Both native player attack calculations call this same durability lookup.
    // Install only at verified BL sites; never hook global inventory operations.
    const std::array<uint64_t,2> sites{
        FindNativeCall(rt,0x30b864,0x30baa0,kNativeDurability),
        FindNativeCall(rt,0x30baa0,0x30bca8,kNativeDurability)};
    if(!sites[0]||!sites[1]){
        LOGW("MimicCombat","native durability call sites unavailable");return;
    }
    for(auto site:sites){
        const uint32_t expected=0x94000000u|(uint32_t((int64_t(kNativeDurability)-int64_t(site))/4)&0x03ffffffu);
        std::string error;
        if(rt.main.HookCall(site,expected,reinterpret_cast<const void*>(&DurabilityHook),&error))++hooks;
        else LOGW("MimicCombat","durability hook: %s",error.c_str());
    }
    LOGI("MimicCombat","native durability hooks %u/2",hooks.load());
}
inline std::string StatusLine(){
    return "Combate Mimic · offline "+std::string(offlineBound.load()?"ativo":"inativo")+
        " · hooks durabilidade "+std::to_string(hooks.load())+"/2"+
        " · amostras offline "+std::to_string(offlineSamples.load())+
        " · atributos lidos "+std::to_string(statReads.load())+
        " · atributos aplicados "+std::to_string(statWrites.load())+
        " · durabilidades lidas "+std::to_string(durReads.load())+
        " · durabilidades usadas "+std::to_string(durUsed.load())+
        " · usadas offline "+std::to_string(offlineDurUsed.load())+
        " · sem durabilidade correspondente "+std::to_string(durMisses.load())+
        CombatStateReport()+"\n"+authority::StatusLine();
}
}
