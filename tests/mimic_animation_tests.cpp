#include "runtime/mimic_animation/animation_trigger_release.h"
#include "runtime/mimic_animation/animation_probe_policy.h"
#include "runtime/mimic_animation/animation_continuous.h"
#include "runtime/mimic_motion/motion_engine.h"
#include "runtime/mimic_animation/action_events.h"
#include "runtime/mimic_animation/animation_timeline.h"
#include "runtime/mimic_animation/animation_controller.h"
#include "runtime/mimic_animation/pair_clip_policy.h"
#include "runtime/mimic_animation/pair_alignment.h"
#include "runtime/mimic_parry_policy.h"
namespace mimic_recovery=dsr::network_animation;
namespace mimic_probe=dsr::player_mimic::animation::probe_policy;
constexpr uint64_t ProbeHandle(int id,int slot){
    return uint64_t(uint32_t(slot))<<32|uint32_t(id);
}
constexpr bool MimicProbePolicyTests(){
    using B=mimic_probe::HandleBinding;
    if(mimic_probe::ClassifyHandleBinding(false,0,-1,false,false)!=B::Unbound||
       mimic_probe::ClassifyHandleBinding(true,0,-1,false,false)!=B::Empty||
       mimic_probe::ClassifyHandleBinding(true,ProbeHandle(9000,29),9000,false,false)!=B::InvalidSlot||
       mimic_probe::ClassifyHandleBinding(true,ProbeHandle(9000,0),-1,false,false)!=B::NoRequest||
       mimic_probe::ClassifyHandleBinding(true,ProbeHandle(9000,0),9001,false,true)!=B::RequestMismatch||
       mimic_probe::ClassifyHandleBinding(true,ProbeHandle(9000,0),9000,true,false)!=B::Pending||
       mimic_probe::ClassifyHandleBinding(true,ProbeHandle(9000,0),9000,false,true)!=B::Active||
       mimic_probe::ClassifyHandleBinding(true,ProbeHandle(9000,0),9000,false,false)!=B::MissingTrack)
        return false;
    using O=mimic_probe::SelectionOwner;
    if(mimic_probe::ClassifySelectionOwner(false,true,true,true)!=O::Unavailable||
       mimic_probe::ClassifySelectionOwner(true,true,true,true)!=O::NativePassive||
       mimic_probe::ClassifySelectionOwner(true,false,true,true)!=O::NetworkWriter||
       mimic_probe::ClassifySelectionOwner(true,false,true,false)!=O::NativeController||
       mimic_probe::ClassifySelectionOwner(true,false,false,true)!=O::NativeController)
        return false;
    using P=mimic_probe::PosePipelineStatus;
    using C=mimic_probe::TrackClockStatus;
    if(mimic_probe::ClassifyPosePipeline(false,true,true,C::Advancing)!=P::Unavailable||
       mimic_probe::ClassifyPosePipeline(true,false,true,C::Advancing)!=P::ConsumerIdle||
       mimic_probe::ClassifyPosePipeline(true,true,false,C::Advancing)!=P::ControllerUnbound||
       mimic_probe::ClassifyPosePipeline(true,true,true,C::Unknown)!=P::TimelineUnknown||
       mimic_probe::ClassifyPosePipeline(true,true,true,C::Stalled)!=P::TimelineStalled||
       mimic_probe::ClassifyPosePipeline(true,true,true,C::Rewound)!=P::TimelineRewound||
       mimic_probe::ClassifyPosePipeline(true,true,true,C::Advancing)!=P::ConsumerAndTimelineAdvancing||
       mimic_probe::PosePipelineStatusName(P::ConsumerAndTimelineAdvancing)==nullptr)
        return false;
    const mimic_probe::TrackClockSample start{9000,17,0,2,100,1000,true};
    const auto advancing=mimic_probe::ObserveTrackClock(
        start,{9000,17,0,2,240,1000,true},250);
    if(advancing.status!=C::Advancing||advancing.deltaMs!=140||advancing.windowMs!=250)return false;
    const auto stalled=mimic_probe::ObserveTrackClock(
        start,{9000,17,0,2,100,1000,true},250);
    if(stalled.status!=C::Stalled||stalled.deltaMs!=0)return false;
    const auto wrapped=mimic_probe::ObserveTrackClock(
        {9000,17,0,2,910,1000,true},{9000,17,0,2,30,1000,true},250);
    if(wrapped.status!=C::Advancing||wrapped.deltaMs!=120)return false;
    const auto rewound=mimic_probe::ObserveTrackClock(
        {9000,17,0,2,700,1000,true},{9000,17,0,2,300,1000,true},250);
    if(rewound.status!=C::Rewound||rewound.deltaMs!=-400)return false;
    if(mimic_probe::ObserveTrackClock(start,{9000,18,0,2,240,1000,true},250).status!=C::Unknown||
       mimic_probe::ObserveTrackClock(start,{9000,17,0,2,240,1000,true},5).status!=C::Unknown||
       mimic_probe::ObserveTrackClock(start,{9000,17,0,3,240,1000,true},250).status!=C::Unknown||
       mimic_probe::ObserveTrackClock(start,{9000,17,1,2,240,1000,true},250).status!=C::Unknown)
        return false;
    return true;
}
static_assert(MimicProbePolicyTests());
constexpr bool MimicManualGraphOwnershipTests(){
    return mimic_recovery::IsManualGraphTick(0x1000,0x1000)&&
        !mimic_recovery::IsManualGraphTick(0x1000,0x2000)&&
        !mimic_recovery::IsManualGraphTick(0x2000,0x1000)&&
        !mimic_recovery::IsManualGraphTick(0,0)&&
        !mimic_recovery::IsManualGraphTick(0x1000,0);
}
static_assert(MimicManualGraphOwnershipTests());
constexpr bool MimicSourceHandoffSlotTests(){
    return mimic_recovery::SourceHandoffRepeatSlot(12,0,9000,3000,9000,(1<<12)|(1<<0))==0&&
        mimic_recovery::SourceHandoffRepeatSlot(12,0,3000,9000,9000,(1<<12)|(1<<0))==12&&
        mimic_recovery::SourceHandoffRepeatSlot(12,0,9000,9000,9000,(1<<12)|(1<<0))==-1&&
        mimic_recovery::SourceHandoffRepeatSlot(12,0,3000,9000,9000,0)==-1&&
        mimic_recovery::SourceHandoffRepeatSlot(29,0,9000,3000,9000,(1<<0))==0;
}
static_assert(MimicSourceHandoffSlotTests());
constexpr bool MimicSourceContinuousHandoffTests(){
    return mimic_recovery::SourceContinuousHandoff(9000,3000,true,false)&&
        !mimic_recovery::SourceContinuousHandoff(9000,9000,true,false)&&
        !mimic_recovery::SourceContinuousHandoff(9000,3000,false,false)&&
        !mimic_recovery::SourceContinuousHandoff(9000,3000,true,true)&&
        !mimic_recovery::SourceContinuousHandoff(-1,3000,true,false)&&
        !mimic_recovery::SourceContinuousHandoff(9000,-1,true,false);
}
static_assert(MimicSourceContinuousHandoffTests());
constexpr bool MimicAnimationRecoveryPolicyTests(){
    constexpr std::array<int32_t,3> empty{-1,-1,-1};
    constexpr std::array<int32_t,3> nonCanonical{-1,-1,9100};
    return mimic_recovery::PlaybackCompletionEvidenceUsable(0)&&
        mimic_recovery::PlaybackCompletionEvidenceUsable(300)&&
        mimic_recovery::PlaybackCompletionEvidenceUsable(1200)&&
        !mimic_recovery::PlaybackCompletionEvidenceUsable(-1)&&
        !mimic_recovery::PlaybackCompletionEvidenceUsable(1201)&&
        mimic_recovery::SameMissingLoopTarget(9000,0,9000,0)&&
        !mimic_recovery::SameMissingLoopTarget(9000,0,9001,0)&&
        !mimic_recovery::SameMissingLoopTarget(9000,0,9000,14)&&
        !mimic_recovery::SameMissingLoopTarget(-1,-1,9000,0)&&
        !mimic_recovery::SameMissingLoopTarget(9000,0,9000,29)&&
        !mimic_recovery::RecoverPersistentLoopForLayer(false,false,419,true)&&
        mimic_recovery::RecoverPersistentLoopForLayer(false,false,420,true)&&
        mimic_recovery::PersistentLoopRecoveryDelayMs(true,true)==1100&&
        mimic_recovery::PersistentLoopRecoveryDelayMs(true,false)==420&&
        mimic_recovery::PersistentLoopRecoveryDelayMs(false,false)==700&&
        !mimic_recovery::RecoverPersistentLoopForLayer(false,true,1099,true)&&
        mimic_recovery::RecoverPersistentLoopForLayer(false,true,1100,true)&&
        !mimic_recovery::RecoverPersistentLoopForLayer(false,false,699,false)&&
        mimic_recovery::RecoverPersistentLoopForLayer(false,false,700,false)&&
        !mimic_recovery::RecoverPersistentLoopForLayer(true,false,2000,true)&&
        mimic_recovery::PersistentLoopRetryDelayMs(true)==450&&
        mimic_recovery::PersistentLoopRetryDelayMs(false)==750&&
        mimic_recovery::SourceTriggerEndedAt(750,1000,2,1000,215)&&
        !mimic_recovery::SourceTriggerEndedAt(750,1000,2,1000,214)&&
        mimic_recovery::SourceTriggerEndedAt(500,1000,2,1000,600)&&
        !mimic_recovery::SourceTriggerEndedAt(500,1000,2,1000,464)&&
        !mimic_recovery::SourceTriggerEndedAt(500,1000,2,0,1200)&&
        !mimic_recovery::SourceTriggerEndedAt(500,1000,2,1000,1201)&&
        mimic_recovery::SourceTriggerEndedAt(500,1000,3,1000,0)&&
        mimic_recovery::RepairActionBinding(true,true,false,true,1,false)&&
        mimic_recovery::RepairActionBinding(true,true,false,true,2,false)&&
        !mimic_recovery::RepairActionBinding(false,true,false,true,1,false)&&
        !mimic_recovery::RepairActionBinding(true,false,false,true,1,false)&&
        !mimic_recovery::RepairActionBinding(true,true,true,true,1,false)&&
        !mimic_recovery::RepairActionBinding(true,true,false,false,1,false)&&
        !mimic_recovery::RepairActionBinding(true,true,false,true,3,false)&&
        !mimic_recovery::RepairActionBinding(true,true,false,true,1,true)&&
        mimic_recovery::ActionControllerOffset(0,1)==0x78&&
        mimic_recovery::ActionControllerOffset(14,0)==0x70&&
        mimic_recovery::ActionControllerOffset(12,0)==0x78&&
        mimic_recovery::ActionControllerOffset(28,1)==0x70&&
        mimic_recovery::ActionControllerOffset(28,-1)==-1&&
        !mimic_recovery::HasRequestedAnimation(empty)&&
        mimic_recovery::HasRequestedAnimation(nonCanonical);
}
static_assert(MimicAnimationRecoveryPolicyTests());
namespace pc=dsr::player_mimic::animation::pair_clip;
static_assert(pc::EntryFromInitiator({10,0x0201}));
namespace pp=dsr::player_mimic::combat::parry;
constexpr bool ParryTracePolicyTests(){
    const pp::TrackMark idle{12,-1,-1,false,false};
    const pp::TrackMark pending{13,-1,-1,true,false};
    const pp::TrackMark active{13,9301,40,false,true};
    if(!pp::NewCandidate(idle,pending)||pp::NewCandidate(pending,pending)||
       !pp::NewCandidate(idle,active)||
       !pp::NewCandidate(active,{13,9301,41,false,true})||
       pp::NewCandidate(active,{13,9301,41,false,false}))return false;

    pp::TraceClock trace{};
    if(!trace.Begin(1000)||!trace.Live(1000)||trace.Poll(1029)||
       !trace.Poll(1030)||trace.Poll(1030)||!trace.Live(1350)||trace.Live(1351)||
       trace.Poll(1351))return false;
    // A clock regression must invalidate the trace instead of extending it.
    pp::TraceClock regressed{};
    if(!regressed.Begin(2000)||regressed.Live(1999)||regressed.Poll(1999))return false;
    // Reject timestamps that would overflow the bounded deadline arithmetic.
    pp::TraceClock overflow{};
    if(overflow.Begin(INT64_MAX-100))return false;
    if(!pp::ReversedEntry(true,1,2)||pp::ReversedEntry(false,1,2)||
       pp::ReversedEntry(true,2,1))return false;

    const pp::Identity identity{1,0,1,2},other{1,1,1,2};
    pp::Window window{};
    if(!window.Open(identity,1,2000,250)||
       !window.Available(identity,2000)||!window.Available(identity,2249)||
       window.Available(identity,2250)||window.Available(other,2100)||
       !window.Consume(identity,2100)||window.active||
       window.Open(identity,1,2200,250)||!window.Open(identity,2,2300,100))return false;
    window.Update(identity,2400);
    return !window.active&&!window.Available(identity,2350);
}
static_assert(ParryTracePolicyTests());
constexpr bool RecipientEchoTests(){
    pc::RecipientEcho echo;
    echo.Observe(9000,40,41,100,1000);
    if(!echo.Owns(40,-1,1100)||!echo.Owns(-1,41,1100)||echo.Owns(42,-1,1100))return false;
    if(echo.Consume(0,9001,28,10,50,2000,4,1150,1200)||
       echo.Consume(0,9000,0,10,50,2000,4,1150,1200)||
       echo.Consume(0,9000,28,10,50,2000,5,1150,1200)||
       echo.Consume(0,9000,28,10,50,2000,4,1150,1500))return false;
    // The peer's independently dispatched reaction arrives after native playback.
    if(!echo.Consume(0,9000,28,10,100,2000,4,1450,1500)||
       !echo.Consume(1,9000,12,22,150,2000,4,1500,1510))return false;
    // It is the same occurrence after both native slots finish.
    if(!echo.Consume(0,9000,28,10,1700,2000,4,3050,3070)||
       echo.Consume(0,9000,28,11,100,2000,4,3100,3120))return false;
    // A new locally confirmed occurrence of the same clip is independent.
    echo.Observe(9000,50,51,100,4000);
    if(!echo.Consume(0,9000,28,12,100,2000,4,4400,4410))return false;
    // Never extend ownership by observing the same allocation again.
    echo.Observe(9000,50,51,2000,7000);
    if(echo.Owns(50,51,7501))return false;
    pc::RecipientEcho expired;
    expired.Observe(9000,1,-1,0,1000);
    return !expired.Consume(0,9000,28,10,200,2000,4,7200,7300);
}
static_assert(RecipientEchoTests());
constexpr bool RecipientEchoFilterTests(){
    std::array<pc::RecipientEcho,2> echoes{};
    echoes[0].Observe(9000,30,31,100,1000);
    echoes[1].Observe(9003,32,33,100,2000);
    std::array<int,123> state{};for(auto& word:state)word=-1;
    state[36]=9000;state[20]=9000;state[8]=3000;
    state[108]=9000;state[109]=28;state[113]=1000;state[114]=2000;state[116]=4;state[117]=10;
    state[111]=4321;state[112]=14;state[118]=300;state[119]=800;state[121]=4;state[122]=20;
    std::array<int,2> retired{-1,-1};
    auto retire=[&](int layer,int,int token){retired[layer]=token;};
    if(pc::FilterRecipientEchoes(echoes,state,2100,2150,retire)!=1||
       retired[0]!=10||retired[1]!=-1||state[108]!=-1||state[117]!=-1||
       state[36]!=-1||state[20]!=-1||state[8]!=3000||state[111]!=4321||state[122]!=20)return false;
    // The independent continuation is retired once, even when surfaced
    // by the opposite source layer; a new same-ID attack is not filtered.
    state[20]=9003;state[111]=9003;state[112]=12;state[118]=100;state[119]=2000;state[121]=4;state[122]=21;
    if(pc::FilterRecipientEchoes(echoes,state,2400,2450,retire)!=1||retired[1]!=21)return false;
    state[20]=9003;state[111]=9003;state[112]=12;state[118]=100;state[119]=2000;state[121]=4;state[122]=22;
    return pc::FilterRecipientEchoes(echoes,state,4000,4050,retire)==0&&state[111]==9003&&retired[1]==21;
}
static_assert(RecipientEchoFilterTests());
namespace pair_identity=dsr::player_mimic::animation;
static_assert(pair_identity::DecodeEntityPairHandle((7u<<20)|(3u<<14)|17u).group==3);
static_assert(pair_identity::DecodeEntityPairHandle((7u<<20)|(3u<<14)|17u).index==17);
static_assert(pair_identity::DecodeEntityPairHandle((28u<<14)|2047u).Valid());
static_assert(!pair_identity::DecodeEntityPairHandle((29u<<14)|1u).Valid());
static_assert(!pair_identity::DecodeEntityPairHandle(2048u).Valid());
static_assert(!pair_identity::DecodeEntityPairHandle(0xffffffffu).Valid());

constexpr bool PairInboxTests(){
    pc::PairInbox inbox;
    if(!inbox.Accept(10,11,{42,0x0201},9000,28,1050))return false;
    // Entry-only packet arrives after the recipient evidence; do not
    // discard the corroborating clip or renew the entry deadline.
    if(!inbox.Accept(10,10,{42,0x0201},-1,-1,1000)||
       inbox.entryAt!=1000||inbox.reaction!=9000)return false;
    if(!inbox.Match({42,0x0102})||inbox.Match({42,0x0102}))return false;
    if(!inbox.Accept(10,12,{42,0x0403},-1,-1,1150)||inbox.closed||!inbox.matched||
       inbox.entryAt!=1000)return false;
    if(!inbox.Accept(10,13,{42,0x0605},-1,-1,1200)||!inbox.closed)return false;
    if(inbox.Accept(10,11,{42,0x0201},9000,28,1050))return false;
    // A second execution of the same param has its own identity.
    if(!inbox.Accept(20,20,{42,0x0201},-1,-1,2000)||inbox.matched||inbox.closed)return false;
    if(inbox.Accept(10,12,{42,0x0201},-1,-1,2100))return false;
    inbox.Expire(3501);
    if(inbox.closed||inbox.PhaseFresh(0,3501))return false;
    inbox.Expire(5501);
    if(!inbox.closed||inbox.Accept(20,21,{42,0x0201},9000,28,2200))return false;
    // Continuation can arrive before entry (or be the first observation).
    if(!inbox.Accept(30,31,{42,0x0403},-1,-1,4000)||inbox.closed)return false;
    if(!inbox.Accept(30,30,{42,0x0201},-1,-1,3900)||inbox.entryAt!=3900||
       !pc::EntryFromInitiator(inbox.entry))return false;
    if(!inbox.Accept(30,32,{42,0x0506},-1,-1,4100)||!inbox.closed)return false;
    return !inbox.Accept(30,30,{42,0x0201},-1,-1,3900);
}
static_assert(PairInboxTests());
constexpr bool VisualEntryProofTests(){
    pc::PairInbox inbox;
    const pc::ClipPlan plan{3201,9000};
    // A sender's actual addressed entry and exact recipient reaction,
    // corroborated by an early source timeline, can play a visual only.
    if(!inbox.Accept(10,10,{42,0x0201},-1,-1,1000))return false;
    if(pc::VisualEntryProof(inbox,plan,1150,1100,100,-1,1.f,1.f))return false;
    if(!inbox.Accept(10,11,{42,0x0201},9000,28,1080))return false;
    if(!pc::VisualEntryProof(inbox,plan,1150,1100,100,-1,1.f,1.f))return false;
    if(pc::VisualEntryProof(inbox,{3201,9001},1150,1100,100,-1,1.f,1.f))return false;
    if(pc::VisualEntryProof(inbox,plan,1150,1100,100,-1,6.26f,1.f))return false;
    if(pc::VisualEntryProof(inbox,plan,1150,1100,100,-1,1.f,6.26f))return false;
    if(pc::VisualEntryProof(inbox,plan,1150,1100,100,1100,1.f,1.f))return false;
    if(pc::VisualEntryProof(inbox,plan,1800,1750,100,-1,1.f,1.f))return false;
    if(pc::VisualEntryProof(inbox,plan,1400,1100,100,-1,1.f,1.f))return false;
    if(pc::VisualEntryProof(inbox,plan,1150,1100,700,-1,1.f,1.f))return false;
    if(!inbox.Match({42,0x0102}))return false;
    if(pc::VisualEntryProof(inbox,plan,1150,1100,100,-1,1.f,1.f))return false;
    inbox={};
    if(!inbox.Accept(15,15,{42,0x0403},-1,-1,1200))return false;
    if(pc::VisualEntryProof(inbox,plan,1250,1210,20,-1,1.f,1.f))return false;
    return true;
}
static_assert(VisualEntryProofTests());
constexpr bool IndependentPhaseEvidenceTests(){
    pc::PairInbox inbox;
    const pc::ClipPlan base{3201,9000},continued{3203,9003};
    // Continuation may be the first observation and need its own reaction.
    if(!inbox.Accept(10,12,{42,0x0403},9003,12,2200))return false;
    if(inbox.entryAt!=-1||inbox.continuationAt!=2200||inbox.reaction!=-1)return false;
    if(!pc::VisualPhaseProof(inbox,continued,1,2300,2250,50,-1,1.f,1.f))return false;
    if(pc::VisualPhaseProof(inbox,base,1,2300,2250,50,-1,1.f,1.f))return false;
    // An entry that arrives before a delayed continuation receipt may not
    // overwrite the actual continuation or restart the obsolete first phase.
    if(!inbox.Accept(10,10,{42,0x0201},9000,28,1000))return false;
    if(inbox.Reaction(0)!=9000||inbox.Reaction(1)!=9003||inbox.PhaseFresh(0,2300))return false;
    if(!inbox.Accept(10,11,{42,0x0403},-1,-1,2100)||inbox.continuationAt!=2100)return false;
    if(!pc::VisualPhaseProof(inbox,continued,1,2300,2250,100,-1,1.f,1.f))return false;
    if(!inbox.Accept(10,13,{42,0x0506},-1,-1,2350))return false;
    if(pc::VisualPhaseProof(inbox,continued,1,2350,2250,100,-1,1.f,1.f))return false;
    if(inbox.Accept(10,14,{42,0x0403},9003,28,2350))return false;
    inbox={};
    if(!inbox.Accept(20,20,{42,0x0201},9000,28,1000))return false;
    inbox.Expire(2700);
    if(inbox.closed||inbox.PhaseFresh(0,2700))return false;
    // A first-phase timeout is not an escape. A later fresh phase with
    // explicit reaction may qualify inside the bounded occurrence.
    if(!inbox.Accept(20,21,{42,0x0403},9003,28,2800))return false;
    if(!pc::VisualPhaseProof(inbox,continued,1,2900,2850,50,-1,1.f,1.f))return false;
    inbox.Expire(4501);
    return inbox.closed&&!inbox.Accept(20,22,{42,0x0403},9003,28,4501);
}
static_assert(IndependentPhaseEvidenceTests());
static_assert(pc::ContactFitsEntry(1250,1000,1100));
static_assert(!pc::ContactFitsEntry(1250,1000,599));
static_assert(!pc::ContactFitsEntry(2300,1000,1100));
static_assert(!pc::ForeignRecipientSlot(false,false,false));
static_assert(pc::ForeignRecipientSlot(false,true,false));
static_assert(pc::ForeignRecipientSlot(false,false,true));
static_assert(!pc::ForeignRecipientSlot(true,true,true));
constexpr bool PairContinuationTests(){
    pc::PairInbox inbox;
    return inbox.Accept(1,1,{42,0x0201},-1,-1,100)&&
        inbox.Match({42,0x0304})&&inbox.matched&&!inbox.Match({42,0x0102});
}
static_assert(PairContinuationTests());
constexpr bool CoalescedPairTests(){
    pc::PairInbox inbox;
    return inbox.Accept(1,1,{42,0x0201},-1,-1,100)&&
           inbox.Accept(1,2,{42,0x0403},-1,-1,200)&&
           !inbox.closed&&inbox.entryAt==100&&inbox.continuationAt==200&&inbox.lastEvidenceAt==200&&
           pc::EntryEvidence({3201,9000},inbox.entry,-1,-1,false)&&
           !inbox.Accept(1,3,{43,0x0403},-1,-1,250)&&
           inbox.Match({42,0x0304});
}
static_assert(CoalescedPairTests());
static_assert(pc::ActiveFromInitiator({42,0x0403}));
static_assert(pc::ActiveInitiatorState(1)&&pc::ActiveInitiatorState(3));
static_assert(!pc::ActiveInitiatorState(0)&&!pc::ActiveInitiatorState(2)&&!pc::ActiveInitiatorState(4));
static_assert(!pc::ActiveInitiatorState(5)&&!pc::ActiveInitiatorState(6));
static_assert(pc::ActiveFromRecipient({42,0x0304}));
static_assert(!pc::ActiveFromInitiator({42,0x0605}));
static_assert(pc::EntryEvidence({3201,9000},{42,0x0403},-1,-1,false));
static_assert(pc::PairDamageCorroborates(20,21,1000,1200,1300,-1,9000));
static_assert(pc::PairDamageCorroborates(20,19,1000,900,1300,9000,9000));
static_assert(!pc::PairDamageCorroborates(20,21,1000,1200,1300,9001,9000));
static_assert(!pc::PairDamageCorroborates(20,10,1000,1200,1300,-1,9000));
static_assert(!pc::PairDamageCorroborates(20,21,1000,700,1300,-1,9000));
static_assert(!pc::PairDamageCorroborates(20,21,1000,1200,2300,-1,9000));
static_assert(!pc::PairDamageCorroborates(20,21,1000,2000,2100,-1,9000));
static_assert(pc::PhasePlan({3201,9000},1).initiator==3203);
static_assert(pc::PhasePlan({3201,9000},1).recipient==9003);
static_assert(!pc::PhasePlan({0xffffff,9000},1).Valid());
static_assert(!pc::PhasePlan({3201,0xffffff},1).Valid());
static_assert(!pc::PhasePlan({3201,9000},2).Valid());
static_assert(pc::ActualPhase({3201,9000},3,233203)==1);
static_assert(pc::ActualPhase({3201,9000},3,234203)==1);
static_assert(pc::ActualPhase({3201,9000},4,9003)==1);
static_assert(pc::ActualPhase({3201,9000},3,233201)==0);
static_assert(pc::ActualPhase({3201,9000},1,233203)==-1);
static_assert(pc::ActualPhase({3201,9000},2,9003)==-1);
static_assert(pc::ActualPhase({3201,9000},6,9003)==-1);
static_assert(pc::PairCaptureCandidate({3201,9000},3,233203,233203,28,false,false,1,.1f,1.f));
static_assert(pc::PairCaptureCandidate({3201,9000},4,9003,9003,12,false,false,2,.1f,1.f));
static_assert(!pc::PairCaptureCandidate({3201,9000},3,233201,233203,28,false,false,1,.1f,1.f));
static_assert(!pc::PairCaptureCandidate({3201,9000},4,9000,9003,12,false,false,2,.1f,1.f));
static_assert(pc::PairCaptureCandidate({3201,9000},3,233201,233201,28,false,false,1,.1f,1.f));
static_assert(pc::SourceFrame(pc::PhasePlan({3201,9000},1),234203,28,100,1000,4,1));
static_assert(pc::PairDamageCorroborates(20,21,1000,1200,1300,9000,9003,9000));
static_assert(!pc::PairDamageCorroborates(20,21,1000,1200,1300,9001,9003,9000));
static_assert(pc::PairCaptureCandidate({3201,9000},4,9000,9000,12,false,false,2,.1f,1.f));
static_assert(!pc::PairCaptureCandidate({3201,9000},5,233201,233201,28,false,false,1,.1f,1.f));
static_assert(pc::PhaseCompatible(.62f,150,250));
static_assert(pc::PhaseCompatible(.71f,300,250));
static_assert(!pc::PhaseCompatible(.91f,500,250));
static_assert(!pc::PhaseCompatible(.10f,650,0));
static_assert(!pc::PhaseCompatible(.20f,150,301));
static_assert(!pc::PhaseCompatible(.20f,150,-1));
static_assert(pc::PairCaptureCandidate({3201,9000},1,233201,233201,28,false,false,1,.1f,1.f));
static_assert(pc::PairCaptureCandidate({3201,9000},2,9000,9000,12,false,false,2,.1f,1.f));
static_assert(!pc::PairCaptureCandidate({3201,9000},2,9000,9001,12,false,false,2,.1f,1.f));
static_assert(!pc::PairCaptureCandidate({3201,9000},2,9000,9000,12,false,true,2,.1f,1.f));
constexpr bool PairWatchTests(){
    pc::PlaybackWatch w;
    w.Begin(4,1000);
    if(w.Holds(1000)||!w.Owns(1000)||w.Update(-1,4,1050)!=pc::WatchResult::Waiting)return false;
    if(w.Update(8,4,1100)!=pc::WatchResult::Started||!w.Holds(1100)||w.Holds(1221))return false;
    if(w.Update(8,4,1150)!=pc::WatchResult::Playing)return false;
    if(w.Update(-1,4,1200)!=pc::WatchResult::Finished||w.Busy(1200))return false;
    w.Begin(4,2000);
    if(w.Update(8,5,2010)!=pc::WatchResult::Failed)return false;
    w.Begin(4,3000);
    if(w.Update(-1,4,3301)!=pc::WatchResult::Failed)return false;
    return !w.Holds(3301)&&!w.Owns(3301);
}
static_assert(PairWatchTests());
constexpr bool OwnedPairPlaybackTests(){
    using P=pc::PlaybackProtection;
    pc::PlaybackWatch w;
    w.Begin(4,0);
    if(pc::ProtectOwnedPlayback(w,100,-1,-1,4,true,false)!=P::Pending)return false;
    if(pc::ProtectOwnedPlayback(w,130,8,-1,4,false,false)!=P::Active)return false;
    if(pc::ProtectOwnedPlayback(w,250,-1,8,4,false,false)!=P::Active)return false;
    if(pc::ProtectOwnedPlayback(w,900,8,9,4,false,false)!=P::Active)return false;
    if(pc::ProtectOwnedPlayback(w,910,8,9,5,false,false)!=P::Release)return false;
    if(pc::ProtectOwnedPlayback(w,920,8,9,4,false,true)!=P::Release)return false;
    if(pc::ProtectOwnedPlayback(w,930,10,11,4,false,false)!=P::Release)return false;
    if(pc::ProtectOwnedPlayback(w,3501,8,9,4,false,false)!=P::Release)return false;
    w.Begin(4,0);
    if(pc::ProtectOwnedPlayback(w,181,-1,-1,4,true,false)!=P::Release)return false;
    w.Begin(4,0);
    return pc::ProtectOwnedPlayback(w,301,8,-1,4,false,false)==P::Release;
}
static_assert(OwnedPairPlaybackTests());
constexpr bool MirroredPairWatchTests(){
    using W=pc::WatchResult;
    pc::PlaybackWatch watch;watch.Begin(7,1000);
    if(watch.UpdateMirrored(8,-1,7,1060)!=W::Started)return false;
    if(watch.UpdateMirrored(8,9,7,1110)!=W::Playing||watch.mirroredToken!=9)return false;
    if(watch.UpdateMirrored(-1,9,7,1300)!=W::Playing||watch.localToken!=9)return false;
    if(watch.UpdateMirrored(12,9,7,1320)!=W::Playing||watch.mirroredToken>=0)return false;
    if(watch.UpdateMirrored(12,-1,7,1330)!=W::Finished)return false;
    watch.Begin(7,2000);
    if(watch.UpdateMirrored(8,-1,7,2050)!=W::Started)return false;
    if(watch.UpdateMirrored(8,9,7,2300)!=W::Playing||watch.mirroredToken>=0)return false;
    if(watch.UpdateMirrored(-1,9,7,2310)!=W::Finished)return false;
    watch.Begin(7,3000);
    if(watch.UpdateMirrored(8,9,7,3050)!=W::Started)return false;
    if(watch.UpdateMirrored(-1,9,8,3060)!=W::Failed)return false;
    watch.Begin(7,4000);
    if(watch.UpdateMirrored(8,9,7,4050)!=W::Started)return false;
    return watch.UpdateMirrored(-1,9,7,7501)==W::Failed;
}
static_assert(MirroredPairWatchTests());
constexpr bool VisualRepairTests(){
    pc::VisualRepair r;
    r.Observe(10,1000);
    if(r.Ready(1050,.10f,false,false,false))return false;
    r.Observe(10,1100);
    if(!r.Ready(1100,.15f,false,false,false))return false;
    if(r.Ready(1100,.15f,true,false,false)||r.Ready(1100,.15f,false,true,false)||
       r.Ready(1100,.15f,false,false,true)||r.Ready(1100,.71f,false,false,false))return false;
    r.attempted=true;r.Observe(10,1200);
    if(r.Ready(1200,.20f,false,false,false))return false;
    r.Observe(10,1800);r.Observe(10,1900);
    if(!r.Ready(1900,.10f,false,false,false)||!r.MarkObserved()||r.MarkObserved())return false;
    return !r.Ready(1900,.10f,false,false,false);
}
static_assert(VisualRepairTests());
constexpr bool VisualPhaseRepairTests(){
    pc::VisualRepair r;
    if(!r.ObservePhase(10,0,1000)||!r.MarkObserved()||r.Ready(1100,.2f,false,false,false))return false;
    if(!r.ObservePhase(10,1,1100)||r.observed||r.Ready(1150,.1f,false,false,false))return false;
    if(r.ObservePhase(10,0,1150)||r.phase!=1)return false;
    if(!r.ObservePhase(10,1,1200)||!r.Ready(1200,.2f,false,false,false))return false;
    r.attempted=true;
    return !r.ObservePhase(10,0,1250)&&!r.Ready(1250,.3f,false,false,false);
}
static_assert(VisualPhaseRepairTests());
static_assert(pc::ReactionOnlyWindow(1000,900,-1,-1));
static_assert(pc::ReactionOnlyWindow(3000,2900,1000,1000));
static_assert(!pc::ReactionOnlyWindow(1000,99,-1,-1));
static_assert(!pc::ReactionOnlyWindow(1000,1100,-1,-1));
static_assert(!pc::ReactionOnlyWindow(3000,2900,1600,-1));
static_assert(!pc::ReactionOnlyWindow(3000,2900,-1,1600));
static_assert(!pc::ReactionOnlyWindow(3000,2000,-1,-1));
static_assert(pc::ReactionFitsSource(1000,1100,200));
static_assert(pc::ReactionFitsSource(1300,1100,200));
static_assert(!pc::ReactionFitsSource(500,1100,200));
static_assert(!pc::ReactionFitsSource(2050,1100,200));
static_assert(pc::SameVisualSource(3201,10,15,3201,10,20));
static_assert(pc::SameVisualSource(3201,11,15,3201,10,15));
static_assert(!pc::SameVisualSource(3201,11,16,3201,10,15));
static_assert(!pc::SameVisualSource(3201,10,15,3203,10,15));
static_assert(pc::RecipientStartupGrace(0,true,true,true,false,false));
static_assert(pc::RecipientStartupGrace(180,true,true,true,false,false));
static_assert(!pc::RecipientStartupGrace(181,true,true,true,false,false));
static_assert(!pc::RecipientStartupGrace(-1,true,true,true,false,false));
static_assert(!pc::RecipientStartupGrace(25,false,true,true,false,false));
static_assert(!pc::RecipientStartupGrace(25,true,false,true,false,false));
static_assert(!pc::RecipientStartupGrace(25,true,true,false,false,false));
static_assert(!pc::RecipientStartupGrace(25,true,true,true,true,false));
static_assert(!pc::RecipientStartupGrace(25,true,true,true,false,true));
static_assert(pc::KeepLiveOneShot(true,false,-1,false));
static_assert(pc::KeepLiveOneShot(false,true,2,false));
static_assert(!pc::KeepLiveOneShot(false,true,3,false));
static_assert(!pc::KeepLiveOneShot(true,true,2,true));
static_assert(pc::EntryEvidence({9000,9001},{1,0x201},-1,-1,false));
static_assert(pc::EntryEvidence({9000,9001},{1,0x201},9001,28,true));
static_assert(!pc::EntryEvidence({9000,9001},{1,0x201},9002,28,true));
static_assert(!pc::EntryEvidence({9000,9001},{1,0x102},-1,-1,false));
static_assert(!pc::EntryEvidence({9000,9001},{1,0x201},9001,28,false));
static_assert(!pc::EntryFromInitiator({10,0x0102}));
static_assert(pc::Corroborates({3201,9000},{10,0x0201},9000,28));
static_assert(!pc::Corroborates({3201,9000},{10,0x0201},9001,28));
static_assert(!pc::Corroborates({3201,9000},{10,0x0201},9000,0));
static_assert(pc::SourceFrame({3201,9000},233201,12,100,1000,2,1));
static_assert(pc::SourceFrame({3201,9000},234201,28,100,1000,4,1));
static_assert(!pc::SourceFrame({3201,9000},233201,12,950,1000,2,1));
static_assert(!pc::SourceFrame({3201,9000},233201,12,100,1000,3,1));
static_assert(!pc::SourceFrame({3201,9000},233201,0,100,1000,2,1));
static_assert(!pc::Fresh(-1,900)&&pc::Fresh(900,900)&&!pc::Fresh(901,900));
#include "runtime/mimic_animation/critical_actions.h"
using dsr::player_mimic::animation::CriticalObservation;
using dsr::player_mimic::animation::NewCritical;
using dsr::player_mimic::animation::ValidPvpReaction;
using dsr::player_mimic::animation::ResolvedSpecialAction;
static_assert(ValidPvpReaction(100,-1,-1));
using dsr::player_mimic::animation::PairEvidence;
using dsr::player_mimic::animation::PairFields;
using dsr::player_mimic::animation::MirroredPair;
static_assert(PairFields(0,-1,-1,{10,0x0201}));
static_assert(PairFields(0,9000,28,{10,0x0201}));
// Generic receipt validation remains strict; a locally resolved ThrowParam
// can identify a non-catalogue recipient only in explicit evidence.
static_assert(PairFields(0,123,28,{10,0x0201}));
// Pair evidence may accompany positively applied PvP damage when its reaction and phase agree.
static_assert(!PairFields(0,123,28,{}));
static_assert(PairFields(1,123,28,{10,0x0201}));
static_assert(!PairFields(0,0x1000000,28,{10,0x0201}));
static_assert(PairFields(0,9000,12,{10,0x0201}));
static_assert(PairFields(0,9003,12,{10,0x0403}));
static_assert(PairFields(1,9003,12,{10,0x0403}));
static_assert(!PairFields(0,9003,12,{10,0x0304}));
static_assert(!PairFields(0,9003,12,{10,0x0605}));
static_assert(PairFields(1,9000,28,{10,0x0201}));
static_assert(!PairFields(0,9000,0,{10,0x0201}));
static_assert(!PairFields(0,9000,28,{10,0x0102}));
static_assert(PairFields(10,-1,-1,{10,0x0201}));
static_assert(!PairFields(0,-1,-1,{10,0x0401}));
static_assert(!PairFields(0,-1,-1,{-1,0x0201}));
static_assert(PairFields(10,-1,-1,{}));
static_assert(MirroredPair({10,0x0201},{10,0x0102}));
static_assert(!MirroredPair({10,0x0201},{11,0x0102}));
static_assert(!MirroredPair({10,0x0201},{10,0x0201}));
static_assert(dsr::player_mimic::animation::NativePairStates(1,2));
static_assert(dsr::player_mimic::animation::NativePairStates(4,3));
static_assert(dsr::player_mimic::animation::NativePairStates(5,6));
static_assert(!dsr::player_mimic::animation::NativePairStates(1,4));
static_assert(!dsr::player_mimic::animation::NativePairStates(0,0));
static_assert(dsr::player_mimic::animation::NativePairIdentity(10,11,11,10,200,200));
static_assert(!dsr::player_mimic::animation::NativePairIdentity(10,11,11,12,200,200));
static_assert(!dsr::player_mimic::animation::NativePairIdentity(10,11,11,10,200,201));
static_assert(!ValidPvpReaction(0,-1,-1));
static_assert(ValidPvpReaction(0,9000,14));
static_assert(!ValidPvpReaction(1,9000,29));
static_assert(!ValidPvpReaction(1,12,0));
static_assert(NewCritical({},CriticalObservation{9000,0,4}));
static_assert(!NewCritical({9000,0,4},{9000,0,4}));
static_assert(NewCritical({9000,0,4},{9000,0,5}));
static_assert(ResolvedSpecialAction(123,123,1,false,false,.2f,1.f));
static_assert(!ResolvedSpecialAction(123,124,1,false,false,.2f,1.f));
static_assert(!ResolvedSpecialAction(123,123,1,false,true,.2f,1.f));
#include "runtime/network_animation.h"
#include "runtime/hybrid_animation/critical_capture.h"
#include <cstdlib>
#include <iostream>
#define CHECK(condition) do { if (!(condition)) { std::cerr << "failed at " << __LINE__ << ": " << #condition << '\n'; return EXIT_FAILURE; } } while(false)
int main(){
    {
        namespace pa=dsr::player_mimic::animation::pair_alignment;
        pa::Alignment alignment{};
        const pa::Transform from{{0.f,0.f,0.f},3.1f};
        const pa::Transform first{{.2f,0.f,0.f},3.12f};
        const pa::Transform second{{.8f,0.f,0.f},-3.12f};
        const pa::Transform final{{1.f,0.f,0.f},-3.1f};
        pa::Transform out{};
        CHECK(pa::kWindowFrames==60&&pa::kStartFrame==2&&pa::kPublishIntervalMs==40);
        CHECK(alignment.Begin(1,1,1000,from,first));
        CHECK(!alignment.Sample(1000,out)&&alignment.active);
        CHECK(alignment.UpdateTarget(1,3,1040,second));
        CHECK(!alignment.UpdateTarget(1,3,1041,first));
        CHECK(!alignment.UpdateTarget(2,4,1050,final));
        CHECK(alignment.Sample(1080,out));
        CHECK(out.position[0]>.2f&&out.position[0]<.8f);
        CHECK(alignment.UpdateTarget(1,60,1200,final)&&alignment.finalFrame);
        CHECK(!alignment.UpdateTarget(1,61,1210,final));
        CHECK(alignment.Sample(1500,out)&&alignment.active);
        CHECK(alignment.Sample(1650,out)&&!alignment.active);
        CHECK(std::abs(out.position[0]-1.f)<.001f&&std::abs(out.yaw-final.yaw)<.001f);
        CHECK(!alignment.Sample(1660,out)&&!alignment.Begin(1,1,1700,from,first));
        CHECK(alignment.Begin(2,1,1800,from,first));
        CHECK(alignment.Sample(1850,out));
        CHECK(!alignment.Sample(1849,out)&&!alignment.active);
        CHECK(!alignment.Begin(2,1,1900,from,first));
        CHECK(alignment.Begin(3,1,2000,from,first));
        CHECK(!alignment.Sample(2351,out)&&!alignment.active);
        CHECK(alignment.Begin(4,1,2400,from,first));
        alignment.Cancel();
        CHECK(!alignment.Sample(2450,out)&&!alignment.Begin(4,1,2500,from,first));
        const pa::Transform tooFar{{3.f,0.f,0.f},0.f};
        CHECK(!alignment.Begin(5,1,2600,from,tooFar));
    }
    {
    namespace mot=dsr::player_mimic::motion;
    mot::AdaptiveDelay stable;
    for(int i=0;i<80;++i)stable.OnArrival(8,false,42);
    CHECK(stable.PresentationDelayMs()>=40&&stable.PresentationDelayMs()<60);
    mot::AdaptiveDelay jitter;
    for(int i=0;i<80;++i)jitter.OnArrival(i%2?90:10,i%4==0,42);
    CHECK(jitter.PresentationDelayMs()>stable.PresentationDelayMs());
    CHECK(jitter.PresentationDelayMs()<=150);
    const auto steadyDelay=stable.PresentationDelayMs();
    for(int i=0;i<80;++i)stable.OnArrival(8,false,125);
    CHECK(stable.PresentationDelayMs()==steadyDelay);
    mot::PresentationClock clock;
    auto last=clock.Advance(1000,75);
    for(int i=1;i<=30;++i){
        const int64_t now=1000+i*16;const auto next=clock.Advance(now,i<10?145:40);
        CHECK(next>=last&&next<=now&&next-last<=24);
        last=next;
    }
    CHECK(last==1480-40);
    CHECK(mot::NormalizeSampleTime(1000,1040,1090,42)==1082);
    CHECK(mot::NormalizeSampleTime(900,1040,1090,42)==900);
    CHECK(mot::NormalizeSampleTime(1050,1040,1090,42)==1050);
    CHECK(mot::NormalizeSampleTime(1040,1040,1040,0)==1041);
    const float half=1.f-mot::SmoothingAlpha(1.f/120.f,.035f);
    CHECK(std::fabs((1.f-mot::SmoothingAlpha(1.f/60.f,.035f))-half*half)<.0001f);
    mot::SnapshotRing ring;
    mot::Pose first{};first.t=1000;first.seq=1;first.vel={3,0,0};first.moving=true;
    auto next=first;next.t=1042;next.seq=2;next.pos={.126f,0,0};
    CHECK(ring.Add(first)==mot::SnapshotRing::Push::Accepted);
    CHECK(ring.Add(next)==mot::SnapshotRing::Push::Accepted);
    const auto predicted=mot::SampleAt(ring,1060,mot::Tuning{});
    CHECK(predicted.valid&&predicted.extrapolated&&predicted.pose.pos.x>next.pos.x);
    auto stopped=next;stopped.seq=3;stopped.t=1084;stopped.moving=false;stopped.vel={};
    CHECK(ring.Add(stopped)==mot::SnapshotRing::Push::Accepted);
    CHECK(mot::SampleAt(ring,1200,mot::Tuning{}).held&&!mot::SampleAt(ring,1200,mot::Tuning{}).extrapolated);
    }
    using namespace dsr::network_animation;
    CHECK(PlaybackSampleUsable(0)&&PlaybackSampleUsable(500)&&PlaybackSampleUsable(1200));
    CHECK(!PlaybackSampleUsable(-1)&&!PlaybackSampleUsable(1201));
    CHECK(ActionSampleUsable(300)&&!ActionSampleUsable(301)&&!ActionSampleUsable(500));
    CHECK(SourceActionOpen(100,500,2,1000,100));
    CHECK(!SourceActionOpen(100,400,2,1000,280)); // same packet has aged out
    CHECK(SourceActionOpen(100,400,2,0,280)); // verified paused clock
    CHECK(!SourceActionOpen(100,400,2,-1,280));
    CHECK(!SourceActionOpen(100,400,2,1000,301));
    CHECK(!SourceActionOpen(100,400,3,0,0));
    CHECK(!SourceActionOpen(-1,400,2,1000,0));
    CHECK(SourceElapsedAt(100,4000,100)==200); // conservative rate cap
    CHECK(ConsistentPendingTrack(false,100,true,200,false));
    CHECK(ConsistentPendingTrack(true,100,true,100,true));
    CHECK(!ConsistentPendingTrack(true,100,true,200,true));
    CHECK(!ConsistentPendingTrack(true,100,true,100,false));
    CHECK(!ConsistentPendingTrack(true,100,false,100,true));
    TriggerProgress stranded;
    CHECK(!stranded.Observe(9,.3f,1000));
    CHECK(!stranded.Observe(9,.3f,1100));
    CHECK(stranded.Observe(9,.3f,1200));
    CHECK(!stranded.Observe(9,.31f,1210)); // clock resumes
    CHECK(!stranded.Observe(10,.31f,1310)); // allocation recycled
    CHECK(!stranded.Observe(10,.31f,1600)); // observation gap
    CHECK(!stranded.Observe(10,-1.f,1700)); // invalid clock
    CHECK(StrandedTriggerEligible(true,true,false,true,2,false,false,true,true,1.f,.3f));
    CHECK(!StrandedTriggerEligible(true,true,false,true,2,false,false,false,true,1.f,.3f));
    CHECK(!StrandedTriggerEligible(true,true,false,true,2,false,false,true,false,1.f,.3f));
    CHECK(!StrandedTriggerEligible(true,true,true,true,2,false,false,true,true,1.f,.3f));
    CHECK(!StrandedTriggerEligible(true,false,false,true,2,false,false,true,true,1.f,.3f));
    CHECK(!StrandedTriggerEligible(true,true,false,false,2,false,false,true,true,1.f,.3f));
    CHECK(!StrandedTriggerEligible(true,true,false,true,2,true,false,true,true,1.f,.3f));
    CHECK(!StrandedTriggerEligible(true,true,false,true,2,false,true,true,true,1.f,.3f));
    CHECK(!StrandedTriggerEligible(true,true,false,true,3,false,false,true,true,1.f,.3f));
    CHECK(TriggerRelease(true,true,false,true,2,false,true,false,true)==TriggerReleaseDecision::Stop);
    CHECK(TriggerRelease(true,true,false,true,2,false,false,false,true)==TriggerReleaseDecision::Keep);
    CHECK(TriggerRelease(true,true,true,true,2,false,true,false,true)==TriggerReleaseDecision::Keep);
    CHECK(TriggerRelease(true,false,false,true,2,false,true,false,true)==TriggerReleaseDecision::Forget);
    CHECK(MissingLoopProgress(.5f,1.f,1.f,.1f,.04f)>.5f);
    CHECK(MissingLoopProgress(.5f,1.f,1.f,.1f,.04f)<.519f);
    CHECK(MissingLoopProgress(.97f,1.f,1.f,.1f,.04f)==.97f);
    CHECK(MissingLoopProgress(.5f,1.f,1.f,.9f,.04f)==.5f);
    CHECK(MissingLoopProgress(.5f,1.f,1.f,.1f,.2f)==.5f);

    CHECK(ExplicitSlotRepeat(1<<14,14)&&!ExplicitSlotRepeat(1<<14,0));
    CHECK(!ExplicitSlotRepeat(-1,14)&&!ExplicitSlotRepeat(1,-1)&&!ExplicitSlotRepeat(1,29));
    CHECK(LocomotionRepeat(20000,0,20000));
    CHECK(!LocomotionRepeat(20000,14,20000)&&!LocomotionRepeat(20001,0,20000));
    CHECK(!RecoverPersistentLoop(true,false,2000));
    CHECK(!RecoverPersistentLoop(false,true,1099)&&RecoverPersistentLoop(false,true,1100));
    CHECK(!RecoverPersistentLoop(false,false,699)&&RecoverPersistentLoop(false,false,700));
    CHECK(PlaybackLeaseRemaining(0)==1200&&PlaybackLeaseRemaining(500)==700);
    CHECK(PlaybackLeaseRemaining(1201)==0&&PlaybackLeaseRemaining(-1)==0);
    CHECK(RepeatLayer(20000,20000,20000,0,0,true));
    CHECK(!RepeatLayer(20000,30000,20000,0,0,true));
    CHECK(!RepeatLayer(20000,20000,20000,14,0,false));
    CHECK(RepeatLayer(804300,20000,20000,0,1,true));
    CHECK(!CanRetireFromAbsence(false,true)&&CanRetireFromAbsence(true,true));
    LoopWatch watch;
    CHECK(!watch.Observe(100,false,true,1000));
    CHECK(!watch.Observe(100,false,true,2099));
    CHECK(watch.Observe(100,false,true,2100));
    CHECK(!watch.Observe(100,true,false,2101));
    CHECK(!watch.Observe(100,false,false,2102));
    CHECK(!watch.Observe(100,false,false,2801));
    CHECK(watch.Observe(100,false,false,2802));
    CHECK(!watch.Observe(200,false,false,2803));
    LoopWatch baseWatch;
    CHECK(!baseWatch.Observe(100,false,false,3000,true));
    CHECK(!baseWatch.Observe(100,false,false,3419,true));
    CHECK(baseWatch.Observe(100,false,false,3420,true));
    CHECK(!baseWatch.Observe(100,true,false,3421,true));
    CHECK(!baseWatch.Observe(100,false,false,3422,true));
    CHECK(!baseWatch.Observe(100,false,false,3841,true));
    CHECK(baseWatch.Observe(100,false,false,3842,true));
    LoopWatch pendingBase;
    CHECK(!pendingBase.Observe(100,false,true,5000,true));
    CHECK(!pendingBase.Observe(100,false,true,6099,true));
    CHECK(pendingBase.Observe(100,false,true,6100,true));
    CHECK(ConfirmedRepeatTrack(100,200,200,true,true,true));
    CHECK(ConfirmedRepeatTrack(100,-1,100,true,true,true));
    CHECK(!ConfirmedRepeatTrack(100,200,300,true,true,true));
    CHECK(!ConfirmedRepeatTrack(100,200,200,false,true,true));
    CHECK(!ConfirmedRepeatTrack(100,200,200,true,false,true));
    CHECK(!ConfirmedRepeatTrack(100,200,200,true,true,false));
    CHECK(NativeTriggerEnded(.999f,1.f,2,false)); // retained final roll pose
    CHECK(!NativeTriggerEnded(.5f,1.f,2,false));
    CHECK(!NativeTriggerEnded(.97f,1.f,2,false));
    CHECK(NativeTriggerEnded(.97f,1.f,2,false,true));
    CHECK(!NativeTriggerEnded(.95f,1.f,2,false,true));
    CHECK(!NativeTriggerEnded(.97f,1.f,2,true,true));
    CHECK(!NativeTriggerEnded(.999f,1.f,2,true));
    CHECK(!NativeTriggerEnded(.999f,1.f,-1,false));
    CHECK(!NativeTriggerEnded(0.f,0.f,2,false));
    CHECK(NativeTriggerEnded(.5f,1.f,3,false));
    CHECK(TriggerRelease(true,true,false,true,2,false,false,true)==TriggerReleaseDecision::Stop);
    CHECK(TriggerRelease(true,true,true,true,2,false,false,true)==TriggerReleaseDecision::Keep);
    CHECK(!ActionOwnsSlot(true,true,false,true,NativeTriggerEnded(.999f,1.f,2,false),false,true));
    CHECK(ReprocessContinuous(false,1,0)&&ReprocessContinuous(true,0,0));
    CHECK(!ReprocessContinuous(false,1,1)&&!ReprocessContinuous(false,0,1));
    CHECK(PersistentKey(804300,20000,true)==20000);
    CHECK(PersistentKey(804301,20000,true)==20000);
    CHECK(PersistentKey(804300,20000,false)==804300);
    CHECK(PersistentTrackMatches(20000,20000,804301,804300,true,false));
    CHECK(!PersistentTrackMatches(20000,20000,804301,804300,true,true));
    CHECK(!PersistentTrackMatches(20000,20001,804301,804300,true,false));
    CHECK(!PersistentTrackMatches(20000,20000,804301,-1,true,false));
    CHECK(!UnresolvedTrackMayBeLive(true,true,false));
    CHECK(UnresolvedTrackMayBeLive(true,true,true));
    CHECK(!UnresolvedTrackMayBeLive(true,false,true));
    CHECK(UnresolvedTrackMayBeLive(false,true,false));
    CHECK(IndependentUpperRepeat(100,200,1<<14));
    CHECK(!IndependentUpperRepeat(100,100,1<<14));
    CHECK(!IndependentUpperRepeat(100,200,0));
    CHECK(!IndependentUpperRepeat(100,-1,1<<14));
    CHECK(!IndependentUpperRepeat(100,200,-1));
    CHECK(PreferResolvedGripClip(2,804300,20000,true,true));
    CHECK(PreferResolvedGripClip(3,804300,20000,true,true));
    CHECK(!PreferResolvedGripClip(1,804300,20000,true,true));
    CHECK(!PreferResolvedGripClip(3,804300,20000,true,false));
    CHECK(!PreferResolvedGripClip(3,804300,20000,false,true));
    CHECK(!PreferResolvedGripClip(3,20000,20000,true,true));
    CHECK(NativeTickGraceMs(0)==200);
    CHECK(NativeTickGraceMs(3)==200);
    CHECK(NativeTickGraceMs(301)==200);
    CHECK(NativeTickGraceMs(17)==51);
    CHECK(NativeTickGraceMs(33)==99);
    CHECK(NativeTickGraceMs(60)==180);
    CHECK(NativeTickGraceMs(100)==300); // three measured 100 ms peer periods
    CHECK(BlendNativeTickInterval(0,33)==33);
    CHECK(BlendNativeTickInterval(33,37)==34);
    CHECK(BlendNativeTickInterval(33,3)==33);
    CHECK(BlendNativeTickInterval(33,301)==33);
    CHECK(BlendNativeTickInterval(500,34)==34);
    CHECK(ManualTickGate(100,80,17,0,0)==ManualTickReadiness::NoSourceTick);
    CHECK(ManualTickGate(100,80,17,3,3)==ManualTickReadiness::SourceTickAlreadyUsed);
    CHECK(ManualTickGate(100,80,0,3,2)==ManualTickReadiness::NativeTickRecent);
    CHECK(ManualTickGate(280,80,0,3,2)==ManualTickReadiness::Ready);
    CHECK(ManualTickGate(100,80,17,3,2)==ManualTickReadiness::NativeTickRecent);
    CHECK(ManualTickGate(140,80,17,3,2)==ManualTickReadiness::Ready);
    // A 33 ms peer cadence gets a 99 ms grace even when the local player
    // ticks at 17 ms; manual advancement must not race a healthy peer tick.
    CHECK(ManualTickGate(140,80,33,3,2)==ManualTickReadiness::NativeTickRecent);
    CHECK(ManualTickGate(180,80,33,3,2)==ManualTickReadiness::Ready);
    CHECK(ManualTickGate(100,0,17,3,2)==ManualTickReadiness::Ready);
    CHECK(!NeedsManualTick(100,80,17,3,2));
    CHECK(NeedsManualTick(140,80,17,3,2));
    CHECK(!NeedsManualTick(140,80,17,3,3));
    CHECK(NeedsManualTick(100,0,17,3,2));
    CHECK(!NeedsManualTick(100,0,17,0,0));
    CHECK(ProtectLiveRequest(true,true,false,true));
    CHECK(ProtectLiveRequest(true,true,true,false));
    CHECK(!ProtectLiveRequest(true,true,false,false));
    CHECK(!ProtectLiveRequest(false,true,true,true));
    CHECK(!ProtectLiveRequest(true,false,true,true));
    CHECK(ExplicitRepeat(200,200,100,14,1<<14,false));
    CHECK(!ExplicitRepeat(200,300,100,14,1<<14,false));
    CHECK(!ExplicitRepeat(200,200,100,14,0,false));
    CHECK(ExplicitRepeat(804300,100,100,0,1,true));
    CHECK(PairBodySlots(true,false,false));
    CHECK(!PairBodySlots(false,false,false));
    CHECK(!PairBodySlots(true,true,false));
    CHECK(!PairBodySlots(true,false,true));
    CHECK(SlowLoopAdvance(.5f,1.f,.2f,.4f,1.f)>.5f);
    CHECK(SlowLoopAdvance(.5f,1.f,.2f,1.f,1.f)==.5f);
    CHECK(SlowLoopAdvance(.5f,1.f,-.2f,.4f,1.f)==.5f);
    CHECK(SlowLoopAdvance(.99f,1.f,.2f,.4f,1.f)==.99f);
    const auto stalledFirst=ObserveLoopProgress(true,.2f,.2f,1.f,1.f,.016f,0);
    CHECK(stalledFirst.measuredRate==0.f&&stalledFirst.slowSamples==1&&!stalledFirst.skip);
    const auto stalledSecond=ObserveLoopProgress(true,.2f,.2f,1.f,1.f,.016f,stalledFirst.slowSamples);
    CHECK(stalledSecond.measuredRate==0.f&&stalledSecond.slowSamples==2);
    const auto resumed=ObserveLoopProgress(true,.2f,.216f,1.f,1.f,.016f,stalledSecond.slowSamples);
    CHECK(resumed.measuredRate>.99f&&resumed.slowSamples==0);
    const auto wrapped=ObserveLoopProgress(true,.99f,.01f,1.f,1.f,.02f,0);
    CHECK(wrapped.measuredRate>.99f&&wrapped.slowSamples==0);
    // A mid-cycle rewind is not evidence of a legitimate loop wrap.
    const auto backwardJump=ObserveLoopProgress(true,.72f,.31f,1.f,1.f,.016f,2);
    CHECK(backwardJump.measuredRate<0.f&&backwardJump.slowSamples==0);
    const auto genuineWrap=ObserveLoopProgress(true,.91f,.02f,1.f,1.f,.11f,0);
    CHECK(genuineWrap.measuredRate>.99f&&genuineWrap.slowSamples==0);
    const auto changedToken=ObserveLoopProgress(false,.2f,.2f,1.f,1.f,.016f,1);
    CHECK(changedToken.measuredRate<0.f&&changedToken.slowSamples==0);
    const auto tooSoon=ObserveLoopProgress(true,.2f,.2f,1.f,1.f,.005f,1);
    CHECK(tooSoon.skip&&tooSoon.measuredRate<0.f&&tooSoon.slowSamples==1);
    const auto tooLate=ObserveLoopProgress(true,.2f,.2f,1.f,1.f,.121f,1);
    CHECK(!tooLate.skip&&tooLate.measuredRate<0.f&&tooLate.slowSamples==0);
    // One-shot stays authoritative across an intervening bool snapshot.
    CHECK(ActionOwnsSlot(true,true,true,false,false,false,true));
    CHECK(ActionOwnsSlot(true,true,false,false,false,false,true));
    CHECK(ActionOwnsSlot(true,true,false,true,false,false,false));
    CHECK(!ActionOwnsSlot(true,true,false,true,true,false,true));
    CHECK(!ActionOwnsSlot(true,false,false,true,false,false,true));
    CHECK(!ActionOwnsSlot(true,true,false,false,false,false,false));
    CHECK(!ActionOwnsSlot(true,true,false,true,false,true,false));
    const uint32_t mask=SlotBit(0)|SlotBit(14);
    CHECK(LoopBlocked(mask,0)&&LoopBlocked(mask,14));
    CHECK(!LoopBlocked(mask,1)&&!LoopBlocked(mask,-1));
    CHECK(!LoopBlocked(0,14));
    CHECK(RetireOldLoop(0,2,14,true));
    CHECK(!RetireOldLoop(0,0,14,true));
    CHECK(!RetireOldLoop(0,2,0,true));
    CHECK(!RetireOldLoop(0,2,14,false));
    CHECK(!NewNativeCommandSerial(false,9,8)); // mutex contention preserves the watermark
    CHECK(!NewNativeCommandSerial(true,8,8));
    CHECK(NewNativeCommandSerial(true,9,8));
    CHECK(NativeCommandElapsedMs(100,2000)==200);
    CHECK(NativeCommandElapsedMs(100,500)==50);
    CHECK(NativeCommandElapsedMs(100,0)==100); // native default rate
    CHECK(NativeCommandElapsedMs(100,-1)==100); // unknown rate fallback
    CHECK(NativeCommandElapsedMs(-1,1000)==-1);
    CHECK(NativeCommandElapsedMs(100,4001)==-1);
    CHECK(NativeCommandIdentityCandidate(1234,0,0,0,ProbeHandle(1234,0)));
    CHECK(NativeCommandIdentityCandidate(804301,14,0,0,ProbeHandle(804301,14)));
    CHECK(!NativeCommandIdentityCandidate(-1,0,0,0,ProbeHandle(-1,0)));
    CHECK(!NativeCommandIdentityCandidate(1234,1,0,0,ProbeHandle(1234,1)));
    CHECK(!NativeCommandIdentityCandidate(1234,0,1,0,ProbeHandle(1234,0)));
    CHECK(!NativeCommandIdentityCandidate(1234,0,0,1,ProbeHandle(1234,0)));
    CHECK(!NativeCommandIdentityCandidate(1234,0,0,0,ProbeHandle(1235,0)));
    InstanceId ids;
    TriggerLedger wrap;
    wrap.Consume(0x7ffffffe);
    CHECK(!wrap.Seen(-1));
    CHECK(!wrap.Seen(1));
    wrap.Consume(1);
    CHECK(wrap.Seen(0x7ffffffe));
    CHECK(wrap.Seen(1)&&!wrap.Seen(2));
    TriggerLedger triggers;
    const int loop=ids.Observe(100,0,10,2,.8f,true);
    CHECK(ids.Observe(100,0,11,2,.04f,true)==loop);
    const int action=ids.Observe(200,0,12,2,.1f,false);
    CHECK(!triggers.Seen(action));triggers.Consume(action);CHECK(triggers.Seen(action));
    CHECK(ids.Observe(100,0,13,2,.2f,true)==loop);
    CHECK(ids.Observe(200,0,12,3,.8f,false)==action);
    const int next=ids.Observe(200,0,14,2,.05f,false);
    CHECK(next!=action);CHECK(!triggers.Seen(next));
    InstanceId interrupted;
    const int shortAttack=interrupted.Observe(3000,0,42,2,.04f,false);
    interrupted.Observe(100,0,10,2,.08f,true);
    CHECK(interrupted.Observe(3000,0,42,2,.02f,false)!=shortAttack);
    ActionEvent event{0,42,3000,0,3000,50,700,20,1,1,100,0};
    CHECK(ValidAction(event)&&FreshActionEvent(event,100));
    CHECK(SameAction(event,0,42,3000,0,3000,1));
    CHECK(!SameAction(event,0,43,3000,0,3000,1));
    CHECK(!FreshActionEvent(event,281));
    event[Slot]=14;CHECK(!ValidAction(event));event[Slot]=0;
    event[Rate]=4001;CHECK(!ValidAction(event));event[Rate]=0;
    event[Clip]=9000;CHECK(!ValidAction(event));
    // Same native allocation, new one-shot clock: continuation, not duplicate.
    InstanceId repeated;
    const int first=repeated.Observe(300,0,42,2,.45f,false);
    const int second=repeated.Observe(300,0,42,2,.03f,false);
    CHECK(first!=second);
    CHECK(repeated.Observe(300,0,42,2,.04f,false)==second);
    CHECK(repeated.Observe(300,0,43,2,.035f,false)==second);
    const int again=repeated.Observe(300,0,43,2,.65f,false);
    CHECK(again==second);
    CHECK(repeated.Observe(300,0,43,2,.02f,false)!=second);
    InstanceId commandRestart;
    const int commandFirst=commandRestart.Observe(400,0,55,2,.02f,false);
    const int commandSecond=commandRestart.Observe(400,0,55,2,.03f,false,true);
    CHECK(commandSecond!=commandFirst);
    CHECK(commandRestart.Observe(400,0,55,2,.04f,false)==commandSecond);
    InstanceId mirrored;
    const int mirroredToken=mirrored.Observe(300,0,40,2,.55f,false);
    CHECK(mirrored.Observe(300,14,41,2,.03f,false)==mirroredToken);
    CHECK(mirrored.Observe(300,0,40,2,.60f,false)==mirroredToken);
    using namespace dsr::player_mimic::hybrid_animation;
    NativeLoopWindow native;
    CHECK(native.Wait(100,1000)&&native.until==1045);
    const auto grant=LoopGrant(100,native.until);
    CHECK(GrantMatches(grant,100,1,1044));
    CHECK(!GrantMatches(grant,100,1,1045)&&!GrantMatches(grant,101,1,1010));
    CHECK(!GrantMatches(grant,100,0,1010)&&!GrantMatches(grant,100,3,1010));
    CHECK(!native.Wait(100,1045)&&!native.Wait(100,1100));
    native.Finish();CHECK(!native.Wait(100,1200));
    CHECK(native.Wait(101,1200));native.Cancel();
    CHECK(native.Wait(100,1300));
    CHECK(NativeLoopMayReplace(false,false,true,false,false,false));
    CHECK(NativeLoopMayReplace(false,false,false,true,true,false));
    CHECK(NativeLoopMayReplace(false,false,false,true,false,true));
    CHECK(!NativeLoopMayReplace(false,false,false,true,false,false));
    CHECK(!NativeLoopMayReplace(false,false,false,false,true,false));
    CHECK(!NativeLoopMayReplace(true,false,true,true,true,true));
    CHECK(!NativeLoopMayReplace(false,true,true,true,true,true));
    CHECK(!ReuseNativeRequest(false,true)&&ReuseNativeRequest(true,false));
    CHECK(!CanAdoptAction(true,true)&&CanAdoptAction(false,true));
    CHECK(!CanReleasePose(true,false,false,true,false));
    CHECK(!CanReleasePose(false,true,true,true,false));
    CHECK(!CanReleasePose(false,false,false,false,false));
    CHECK(!CanReleasePose(false,false,false,true,true));
    CHECK(CanReleasePose(false,false,false,true,false));
    CHECK(!UpperActionBlocksPair(true,true,false,true,true,false,true));
    CHECK(UpperActionBlocksPair(true,true,false,true,false,false,false));
    CHECK(UpperActionBlocksPair(true,true,true,false,false,false,true));
    CHECK(!UpperActionBlocksPair(true,false,true,false,false,false,true));
    CHECK(!UpperActionBlocksPair(true,true,false,true,false,true,false));
    CHECK(UpperAvailableForPair(false,false,false,true,true));
    CHECK(!UpperAvailableForPair(true,false,true,true,true));
    CHECK(!UpperAvailableForPair(false,true,true,true,true));
    CHECK(CriticalClip(9000)&&CriticalClip(124201)&&!CriticalClip(120000));
    CHECK(CriticalTrackCandidate(9000,9000,2,false,false,.1f,2.f));
    CHECK(!CriticalTrackCandidate(9000,9000,3,false,false,.1f,2.f));
    CHECK(!CriticalTrackCandidate(9000,9000,2,false,true,.1f,2.f));
    CHECK(!CriticalTrackCandidate(20000,9000,2,false,false,.1f,2.f));
    CHECK(!CriticalTrackCandidate(9000,9000,2,true,false,.1f,2.f));
    CHECK(PhaseStep(.5f,1.f,-.2f,false,false)==.5f);
    CHECK(PhaseStep(.99f,1.f,.1f,true,false)==.99f);
    using NativeTrack=dsr::player_mimic::animation::NativeTrackObservation;
    const NativeTrack nativePrior{9000,3,17,2,.42f,1.2f,false};
    CHECK(nativePrior.Valid());
    auto nativeStable=nativePrior;nativeStable.time=.48f;
    CHECK(nativeStable.Valid()&&!nativeStable.NewOccurrenceFrom(nativePrior));
    auto nativeReplacement=nativePrior;nativeReplacement.id=9001;nativeReplacement.token=18;nativeReplacement.time=.02f;
    CHECK(nativeReplacement.NewOccurrenceFrom(nativePrior));
    auto nativeRestart=nativePrior;nativeRestart.time=.02f;
    CHECK(nativeRestart.NewOccurrenceFrom(nativePrior));
    auto nativeStateStart=nativePrior;nativeStateStart.state=1;nativeStateStart.time=.05f;
    CHECK(nativeStateStart.NewOccurrenceFrom(nativePrior));
    auto nativeLoopChange=nativePrior;nativeLoopChange.loop=true;
    CHECK(nativeLoopChange.NewOccurrenceFrom(nativePrior));
    auto nativeInvalid=nativePrior;nativeInvalid.slot=29;
    CHECK(!nativeInvalid.Valid()&&!nativeInvalid.NewOccurrenceFrom(nativePrior));
    nativeInvalid=nativePrior;nativeInvalid.token=-1;
    CHECK(!nativeInvalid.Valid()&&!nativeInvalid.NewOccurrenceFrom(nativePrior));
    std::cout << "Mimic animation policy tests passed\n";
    return EXIT_SUCCESS;
}
