#include "runtime/mimic_combat.h"
#include "runtime/mimic_combat_state.h"
#include "runtime/mimic_impact.h"
#include "runtime/mimic_combat_guard.h"
#include "runtime/mimic_parry_policy.h"
#include <limits>
using namespace dsr::player_mimic::combat;
static_assert(parry::NewCandidate({1,1,20,false,true},{2,2,21,false,true}));
static_assert(!parry::NewCandidate({1,1,20,false,true},{1,1,20,false,true}));
static_assert(!parry::NewCandidate({1,1,20,false,true},{2,2,21,false,false}));
static_assert(parry::NewCandidate({1,1,20,false,true},{2,1,20,true,true}));
static_assert(parry::ReversedEntry(true,1,2));
static_assert(!parry::ReversedEntry(true,2,1)&&!parry::ReversedEntry(false,1,2));
constexpr bool ParryWindowTests(){
    parry::Window w{};
    constexpr parry::Identity a{1,0,2,3},b{1,1,2,3};
    if(w.Open({},1,1000,400)||w.Open(a,1,1000,0))return false;
    if(!w.Open(a,1,1000,400)||!w.Available(a,1399)||w.Available(b,1100)||w.Available(a,1400))return false;
    if(w.Open(a,1,1100,400)||w.Consume(b,1150)||!w.Consume(a,1150)||w.Consume(a,1151))return false;
    if(w.Open(a,1,1200,400)||!w.Open(a,2,1200,400))return false;
    w.Update(b,1300);
    if(w.active||!w.Open(a,3,1500,400))return false;
    w.Update(a,1499);
    if(w.active||!w.Open(a,4,2000,300))return false;
    w.Update(a,2300);
    if(w.active)return false;
    w.Reset();
    return w.Open(a,1,2400,400);
}
static_assert(ParryWindowTests());
constexpr bool ParryTraceClockTests(){
    parry::TraceClock trace{};
    if(trace.Poll(1000)||trace.Begin(-1)||!trace.Begin(1000))return false;
    if(trace.Poll(1029)||!trace.Poll(1030)||trace.Poll(1030)||trace.Poll(1029))return false;
    if(!trace.Poll(1060)||trace.Poll(1089)||!trace.Poll(1090))return false;
    if(!trace.Live(1350)||!trace.Poll(1350)||trace.Live(1351)||trace.Poll(1380))return false;
    return true;
}
static_assert(ParryTraceClockTests());
static_assert(PairResetRequested(true,-1,9));
static_assert(PairResetRequested(true,9,9));
static_assert(!PairResetRequested(true,9,10));
static_assert(!PairResetRequested(false,9,9));
static_assert(!PairResetRequested(true,0,1));
static_assert(LocalAuthority(false,false,false)==HitAuthority::None);
static_assert(LocalAuthority(false,true,true)==HitAuthority::Host);
static_assert(LocalAuthority(false,true,false)==HitAuthority::Client);
static_assert(LocalAuthority(true,false,false)==HitAuthority::Offline);
static_assert(LocalAuthority(true,true,true)==HitAuthority::Offline);
static_assert(CheckFactionContact(true,false,false));
static_assert(OnlineHit(HitAuthority::Host)&&OnlineHit(HitAuthority::Client));
static_assert(!OnlineHit(HitAuthority::Offline)&&!OnlineHit(HitAuthority::Blocked)&&!OnlineHit(HitAuthority::None));
static_assert(ObserveNativePresentation(HitAuthority::Offline,true));
static_assert(ObserveNativePresentation(HitAuthority::Host,true));
static_assert(ObserveNativePresentation(HitAuthority::Client,true));
static_assert(!ObserveNativePresentation(HitAuthority::Offline,false));
static_assert(!ObserveNativePresentation(HitAuthority::Blocked,true));
constexpr NativeContactKey ordinaryContact{100,200,300,false};
static_assert(ordinaryContact.Matches(100,200,300));
static_assert(!ordinaryContact.Matches(100,200,301));
static_assert(!ordinaryContact.Matches(200,100,300));
static_assert(!ordinaryContact.Matches(101,200,300));
static_assert(!ordinaryContact.Matches(100,201,300));
static_assert(!ordinaryContact.Matches(100,200,0));
constexpr NativeContactKey pairedContact{100,200,0,true};
static_assert(pairedContact.Matches(100,200,301));
static_assert(!pairedContact.Matches(200,100,301));
static_assert(!pairedContact.Matches(100,201,301));
static_assert(!NativeContactKey{}.Matches(100,200,300));
static_assert(CheckFactionContact(false,true,true));
static_assert(!CheckFactionContact(false,false,true));
static_assert(!CheckFactionContact(false,true,false));
static_assert(guard::CoherentPendingAttack(true,3000,false,3000,false));
static_assert(!guard::CoherentPendingAttack(true,3001,false,3000,false));
static_assert(!guard::CoherentPendingAttack(true,3000,true,3000,false));
static_assert(!guard::CoherentPendingAttack(true,3000,false,3000,true));
static_assert(!guard::CoherentPendingAttack(true,-1,false,-1,false));
static_assert(ReservedMimicKey(32760)&&ReservedMimicKey(32764)&&ReservedMimicKey(32765)&&ReservedMimicKey(32766));
static_assert(!ReservedMimicKey(32759)&&!ReservedMimicKey(32767)&&!ReservedMimicKey(0));
static_assert(NativeHitMode(7,HitAuthority::None)==7);
static_assert(NativeHitMode(7,HitAuthority::Offline)==6);
static_assert(NativeHitMode(7,HitAuthority::Host)==6);
static_assert(NativeHitMode(7,HitAuthority::Client)==6);
static_assert(NativeHitMode(6,HitAuthority::Client)==6);
// Authorized online contacts share the native PvE mode. Unknown or
// blocked authority must not be promoted by the mode helper.
static_assert(NativeHitMode(7,HitAuthority::Blocked)==7);
static_assert(NativeHitMode(0,HitAuthority::Host)==0);
static_assert(NativeHitMode(0,HitAuthority::Client)==0);
static_assert(NativeHitMode(5,HitAuthority::Host)==4);
static_assert(NativeHitMode(5,HitAuthority::Client)==4);
static_assert(NativeHitMode(5,HitAuthority::None)==5);
static_assert(NativeHitMode(5,HitAuthority::Blocked)==5);
static_assert(ValidHitReceipt({1,100,0,1,100,80,0}));
static_assert(!ValidHitReceipt({1,100,0,1,100,100,0}));
static_assert(!ValidHitReceipt({1,100,0,1,100,110,0}));
static_assert(!ValidHitReceipt({1,100,5,1,100,80,0}));
static_assert(!ValidHitReceipt({1,100,0,0,100,80,0}));
static_assert(!ValidHitReceipt({1,100,0,1,100,80,3001}));
static_assert(IncomingPairCandidate(true,true,1,0,0));
static_assert(!IncomingPairCandidate(false,true,1,0,0));
static_assert(!IncomingPairCandidate(true,false,1,0,0));
static_assert(!IncomingPairCandidate(true,true,0,0,0));
static_assert(!IncomingPairCandidate(true,true,1,1,0));
static_assert(!IncomingPairCandidate(true,true,1,0,1));
static_assert(IncomingProcessMode(7,true)==6);
static_assert(IncomingProcessMode(6,false)==7);
static_assert(IncomingProcessMode(7,false)==7);
// Legacy visual-only helpers remain for unverified contact paths.
static_assert(IncomingApplyMode(IncomingProcessMode(7,true))==7);
static_assert(IncomingApplyMode(0)==1);
static_assert(RequiresReplicaBinding(false,true,false));
static_assert(RequiresReplicaBinding(false,false,true));
static_assert(!RequiresReplicaBinding(true,true,true));
static_assert(!RequiresReplicaBinding(false,false,false));
static_assert(ScopePvpVisualFallback(true,false));
static_assert(ScopePvpVisualFallback(false,true));
static_assert(!ScopePvpVisualFallback(false,false));
static_assert(RejectUnboundPlayerSource(false,false,true,false));
static_assert(!RejectUnboundPlayerSource(false,false,true,true));
static_assert(!RejectUnboundPlayerSource(true,false,true,false));
static_assert(!RejectUnboundPlayerSource(false,true,true,false));
static_assert(!RejectUnboundPlayerSource(false,false,false,false));
static_assert(VisualOnlyEquilibriumAmount(12,true)==0);
static_assert(VisualOnlyEquilibriumAmount(-4,true)==0);
static_assert(VisualOnlyEquilibriumAmount(12,false)==12);
static_assert(VisualOnlyEquilibriumPartner(0x1234,true)==0);
static_assert(VisualOnlyEquilibriumPartner(0x1234,false)==0x1234);
// Pair damage is a native observed delta; a nested Apply must not be
// reported twice, and an invalid health sample never authorizes damage.
static_assert(ConfirmedPairResidual(100,60,0)==40);
static_assert(ConfirmedPairResidual(100,60,25)==15);
static_assert(ConfirmedPairResidual(100,60,40)==0);
static_assert(ConfirmedPairResidual(100,0,20)==80);
static_assert(ConfirmedPairResidual(100,100,0)==0);
static_assert(ConfirmedPairResidual(100,110,0)==0);
static_assert(ConfirmedPairResidual(100,-1,0)==0);
static_assert(ConfirmedPairResidual(100,60,41)==0);
static_assert(ConfirmedPairResidual(100,60,-1)==0);
static_assert(ConfirmedPairResidual(10000001,0,0)==0);
static_assert(NativePairDamagePath(1,false,false));
static_assert(NativePairDamagePath(2,false,false));
static_assert(NativePairDamagePath(0,true,false));
static_assert(NativePairDamagePath(0,false,true));
static_assert(!NativePairDamagePath(0,false,false));
namespace mcg=dsr::player_mimic::combat::guard;
constexpr mcg::Source Swing(int token,int phase=100){return {3000,0,token,phase,1000,2};}
constexpr mcg::Native Track(int token,int phase=100){return {3000,token,phase,1000,1,1234,false};}
constexpr bool GuardNormalAndMultihit(){
    mcg::Window w{};
    w.ObserveSource(Swing(1),1000,1000);
    if(w.Check(Track(7),1000)!=mcg::Verdict::Allow)return false;
    if(w.Check(Track(7),1000)!=mcg::Verdict::Allow)return false; // nested native pipeline
    w.ObserveSource(Swing(1,200),1100,1100);
    return w.Check(Track(7,200),1100)==mcg::Verdict::Allow&&
           w.Check(Track(7,230),1130)==mcg::Verdict::Allow;
}
constexpr bool GuardSourceStall(){
    mcg::Window w{};w.ObserveSource(Swing(1),1000,1000);
    w.Check(Track(1),1000);
    // Duplicated source phase with newer sample timestamps is not progress.
    w.ObserveSource(Swing(1),1400,1400);
    if(w.Check(Track(1,400),1440)!=mcg::Verdict::Allow)return false;
    w.ObserveSource(Swing(1),1451,1451);
    return w.Check(Track(1,500),1451)==mcg::Verdict::Stalled;
}
constexpr bool GuardNativeStall(){
    mcg::Window w{};w.ObserveSource(Swing(1),1000,1000);
    w.Check(Track(1),1000);
    w.ObserveSource(Swing(1,500),1451,1451);
    if(w.Check(Track(1),1451)!=mcg::Verdict::Stalled)return false;
    return w.Check(Track(1,600),1452)==mcg::Verdict::Stalled;
}
constexpr bool GuardReplayAndRecovery(){
    mcg::Window w{};w.ObserveSource(Swing(1),1000,1000);
    w.Check(Track(7,300),1000);
    if(w.Check(Track(8,20),1010)!=mcg::Verdict::Replay)return false;
    w.ObserveSource(Swing(2),1100,1100);
    if(w.Check(Track(7,350),1100)!=mcg::Verdict::Replay)return false;
    if(w.Check(Track(8,50),1101)!=mcg::Verdict::Replay)return false;
    if(w.Check(Track(9,20),1110)!=mcg::Verdict::Allow)return false;
    w.ObserveSource(Swing(1,300),1120,1120); // out of order
    return w.source.token==2&&w.Check(Track(9,30),1120)==mcg::Verdict::Allow;
}
constexpr bool GuardStopAndExpire(){
    mcg::Window w{};w.ObserveSource(Swing(1),1000,1000);
    w.Check(Track(1),1000);
    auto terminal=Swing(1,900);terminal.state=6;
    w.ObserveSource(terminal,1100,1100);
    if(w.Check(Track(1,200),1100)==mcg::Verdict::Allow)return false;
    w.ObserveSource(Swing(1,950),1110,1110);
    if(w.Check(Track(1,250),1110)==mcg::Verdict::Allow)return false;
    w.ObserveSource(Swing(2),2000,2000);
    return w.Check(Track(2),2801)==mcg::Verdict::NetworkExpired;
}
constexpr bool GuardLoopAndMissing(){
    mcg::Window w{};
    auto loop=Swing(1);loop.state=3;
    w.ObserveSource(loop,1000,1000);
    if(w.Check(Track(1),1000)==mcg::Verdict::Allow)return false;
    w.ObserveSource(Swing(2),1100,1100);
    auto t=Track(2);t.loop=true;
    if(w.Check(t,1100)!=mcg::Verdict::TrackMismatch)return false;
    if(w.Check(Track(2),1101)!=mcg::Verdict::Allow)return false;
    w.ObserveSource({},1200,1200);
    return w.Check(Track(2,200),1200)!=mcg::Verdict::Allow;
}
constexpr bool GuardCannotRearmAfterSilence(){
    mcg::Window w{};w.ObserveSource(Swing(1),1000,1000);
    w.Check(Track(1),1000);
    w.ObserveSource(Swing(1,500),1900,1900);
    if(w.Check(Track(1,500),1900)!=mcg::Verdict::NetworkExpired)return false;
    w.ObserveSource(Swing(2,100),1910,1910);
    return w.Check(Track(2,100),1910)==mcg::Verdict::Allow;
}
static_assert(GuardCannotRearmAfterSilence());
static_assert(GuardNormalAndMultihit());
static_assert(GuardSourceStall());
static_assert(GuardNativeStall());
static_assert(GuardReplayAndRecovery());
static_assert(GuardStopAndExpire());
static_assert(GuardLoopAndMissing());
static_assert(mcg::NewerToken(1,0x7fffffff)&&!mcg::NewerToken(0x7fffffff,1));
static_assert(!mcg::Source{1000,0,1,100,1000,2}.Active()); // unknown/non-offensive
// Missing observations are never damage permission. A short gap can
// recover only on the same occurrence and the same advancing clock.
constexpr bool GuardSourceGap(){
    mcg::Window w{};w.ObserveSource(Swing(1),1000,1000);
    w.Check(Track(7),1000);
    w.ObserveSource({},1040,1040);
    if(w.Check(Track(7,140),1040)!=mcg::Verdict::AwaitingEvidence)return false;
    w.ObserveSource(Swing(1),1060,1060);
    if(w.Check(Track(7,160),1060)!=mcg::Verdict::AwaitingEvidence)return false;
    w.ObserveSource(Swing(1,180),1080,1080);
    return w.Check(Track(7,180),1080)==mcg::Verdict::Allow;
}
constexpr bool GuardNativeGap(){
    mcg::Window w{};w.ObserveSource(Swing(1),1000,1000);
    w.Check(Track(7),1000);
    auto pending=Track(7,140);pending.pending=true;
    if(w.Check(pending,1040)!=mcg::Verdict::AwaitingEvidence)return false;
    if(w.Check(Track(7),1060)!=mcg::Verdict::AwaitingEvidence)return false;
    w.ObserveSource(Swing(1,180),1080,1080);
    if(w.Check(Track(7,180),1080)!=mcg::Verdict::Allow)return false;
    if(w.Check({},1090)!=mcg::Verdict::AwaitingEvidence)return false;
    return w.Check(Track(8,200),1100)==mcg::Verdict::Replay;
}
constexpr bool GuardGapDeadline(){
    mcg::Window w{};w.ObserveSource(Swing(1),1000,1000);w.Check(Track(7),1000);
    w.ObserveSource({},1040,1040);
    w.ObserveSource({},1150,1150);
    w.ObserveSource(Swing(1,200),1191,1191);
    if(w.Check(Track(7,200),1191)==mcg::Verdict::Allow)return false;
    w.ObserveSource(Swing(2),1200,1200);w.Check(Track(8),1200);
    w.Check({},1210);w.Check({},1300);
    return w.Check(Track(8,300),1361)==mcg::Verdict::TrackMismatch;
}
constexpr bool GuardExplicitHandoff(){
    mcg::Window w{};auto swing=Swing(1);swing.request=3000;
    w.ObserveSource(swing,1000,1000);w.Check(Track(7),1000);
    w.ObserveSource({},1040,1040,true);
    w.ObserveSource(Swing(1,150),1050,1050);
    if(w.Check(Track(7,150),1050)==mcg::Verdict::Allow)return false;
    swing.token=2;w.ObserveSource(swing,1100,1100);w.Check(Track(8),1100);
    mcg::Source unknown{};unknown.request=3001;
    w.ObserveSource(unknown,1120,1120);
    w.ObserveSource(Swing(2,150),1150,1150);
    return w.Check(Track(8,150),1150)!=mcg::Verdict::Allow;
}
static_assert(GuardSourceGap());
static_assert(GuardNativeGap());
static_assert(GuardGapDeadline());
static_assert(GuardExplicitHandoff());
namespace mcs=dsr::player_mimic::combat::state_sync;
static_assert(mcs::ValidBalance({-50,100,mcs::ProtectionKnown,9001}));
static_assert(!mcs::ValidBalance({-51,100,0,-1}));
static_assert(!mcs::ValidBalance({101,100,0,-1}));
static_assert(!mcs::ValidBalance({20,100,mcs::Protected,-1}));
static_assert(mcs::Balance{0,100,0,9001}.StaggerCandidate());
static_assert(!mcs::Balance{0,100,mcs::Paired,9001}.StaggerCandidate());
static_assert(!mcs::Balance{0,0,0,9001}.StaggerCandidate());
static_assert(mcs::Fresh(300,100)&&!mcs::Fresh(301,100)&&!mcs::Fresh(-1,0));
static_assert(mcs::ValidResource({100,100})&&!mcs::ValidResource({101,100})&&!mcs::ValidResource({-1,100}));
bool CombatStatePacketTests(){
    Packet packet{};
    mcs::Balance balance{};mcs::Resource resource{};
    if(mcs::GetBalance(packet,0,balance)||mcs::GetResource(packet,0,resource))return false;
    const Stats stats{10,11,12,13,14};
    if(!PutStats(packet,stats)||!PutDurability(packet,3,100,50))return false;
    if(!mcs::PutBalance(packet,{-20,100,mcs::ProtectionKnown|mcs::StabilityLocked,109001})||
       !mcs::PutResource(packet,{14,100}))return false;
    packet=Normalize(packet);
    if(!mcs::GetBalance(packet,400,balance)||balance.current!=-20||balance.maximum!=100||
       balance.critical!=109001||!balance.Unprotected()||!balance.StaggerCandidate()||
       !mcs::GetResource(packet,400,resource)||resource.current!=14||resource.maximum!=100)return false;
    if(mcs::GetBalance(packet,401,balance)||mcs::GetResource(packet,401,resource))return false;
    Stats read{};int32_t durability=0;
    if(!GetStats(packet,read)||read!=stats||!GetDurability(packet,3,100,durability)||durability!=50)return false;
    packet[mcs::kBalanceSlot*kRecordWords+5]=Bits(float(mcs::Protected));
    if(mcs::GetBalance(packet,0,balance))return false;
    if(mcs::PutBalance(packet,{101,100,0,-1})||mcs::GetBalance(packet,0,balance))return false;
    return mcs::GetResource(packet,0,resource);
}
static_assert(OfflineDeferredReactionMode(0,false)==0);
static_assert(OfflineDeferredReactionMode(0,true)==1);
static_assert(OfflineDeferredReactionMode(4,true)==5);
static_assert(OfflineDeferredReactionMode(5,true)==5);
static_assert(OfflineDeferredReactionMode(5,false)==5);
static_assert(OfflineForwardEquilibriumAmount(12,false)==12);
static_assert(OfflineForwardEquilibriumAmount(12,true)==0);
static_assert(OfflineForwardEquilibriumAmount(-4,true)==0);
static_assert(OfflineForwardEquilibriumPartner(0x1234,false)==0x1234);
static_assert(OfflineForwardEquilibriumPartner(0x1234,true)==0);
static_assert(OfflineForwardEquilibriumPartner(0,false)==0);
static_assert(OfflineDeferredReactionDispatchPolicy(true,true,true,true,false,false));
static_assert(!OfflineDeferredReactionDispatchPolicy(false,true,true,true,false,false));
static_assert(!OfflineDeferredReactionDispatchPolicy(true,false,true,true,false,false));
static_assert(!OfflineDeferredReactionDispatchPolicy(true,true,false,true,false,false));
static_assert(!OfflineDeferredReactionDispatchPolicy(true,true,true,false,false,false));
static_assert(!OfflineDeferredReactionDispatchPolicy(true,true,true,true,true,false));
static_assert(!OfflineDeferredReactionDispatchPolicy(true,true,true,true,false,true));
static_assert(OfflineNpcReactionVisualMode(0)==1);
static_assert(OfflineNpcReactionImpactAvailable(true,true));
static_assert(!OfflineNpcReactionImpactAvailable(false,true));
static_assert(OfflineNpcReactionImpactAvailable(false,false));
static_assert(OfflineNpcReactionImpactAvailable(true,false));
static_assert(OfflineNpcReactionVisualMode(2)==3);
static_assert(OfflineNpcReactionForwardPolicy(true,true,true,true,true,true,true,false,0));
static_assert(!OfflineNpcReactionForwardPolicy(false,true,true,true,true,true,true,false,0));
static_assert(!OfflineNpcReactionForwardPolicy(true,false,true,true,true,true,true,false,0));
static_assert(!OfflineNpcReactionForwardPolicy(true,true,false,true,true,true,true,false,0));
static_assert(!OfflineNpcReactionForwardPolicy(true,true,true,false,true,true,true,false,0));
static_assert(!OfflineNpcReactionForwardPolicy(true,true,true,true,false,true,true,false,0));
static_assert(!OfflineNpcReactionForwardPolicy(true,true,true,true,true,false,true,false,0));
static_assert(!OfflineNpcReactionForwardPolicy(true,true,true,true,true,true,false,false,0));
static_assert(!OfflineNpcReactionForwardPolicy(true,true,true,true,true,true,true,true,0));
static_assert(!OfflineNpcReactionForwardPolicy(true,true,true,true,true,true,true,false,1));
static_assert(!impact::NativeHitContextPointerValid(0));
static_assert(!impact::NativeHitContextPointerValid(0x1001));
static_assert(impact::NativeHitContextPointerValid(0x1000));
static_assert(impact::kNativeHitContextBytes==0x1AA);
static_assert(impact::kNativeHitContextAllocationBytes==0x1B0);
bool NativeHitContextTests(){
    alignas(16) std::array<std::byte,impact::kNativeHitContextBytes> source{};
    for(std::size_t i=0;i<source.size();++i)source[i]=std::byte((i*37u)&0xffu);
    impact::NativeHitContext context{};
    if(context.Valid()||context.Data()||!context.Capture(source.data())||!context.Valid()||!context.Data())return false;
    return (reinterpret_cast<uintptr_t>(context.Data())&0xfu)==0&&
        std::memcmp(context.Data(),source.data(),source.size())==0;
}
static_assert(sizeof(impact::NativeHitContext)==0x1B0);
bool NativeDeferredReactionContextTests(){
    alignas(16) std::array<std::byte,impact::kNativeHitContextBytes> descriptor{};
    float nonFinite=std::numeric_limits<float>::quiet_NaN();
    for(std::size_t i=0;i<4;++i)
        std::memcpy(descriptor.data()+i*sizeof(float),&nonFinite,sizeof(nonFinite));
    if(impact::NativeHitReactionInputsPresent(descriptor.data()))return false;
    float positiveInput=.25f;std::memcpy(descriptor.data()+sizeof(float)*2,&positiveInput,sizeof(positiveInput));
    if(!impact::NativeHitReactionInputsPresent(descriptor.data()))return false;
    positiveInput=-.25f;std::memcpy(descriptor.data()+sizeof(float)*2,&positiveInput,sizeof(positiveInput));
    if(impact::NativeHitReactionInputsPresent(descriptor.data()))return false;
    float request=1.f;std::memcpy(descriptor.data()+0x6c,&request,sizeof(request));
    if(!impact::NativeDeferredReactionRequested(descriptor.data()))return false;
    request=.99f;std::memcpy(descriptor.data()+0x6c,&request,sizeof(request));
    if(impact::NativeDeferredReactionRequested(descriptor.data()))return false;
    request=0.f;std::memcpy(descriptor.data()+0x6c,&request,sizeof(request));
    if(impact::NativeDeferredReactionRequested(descriptor.data()))return false;
    request=-1.f;std::memcpy(descriptor.data()+0x6c,&request,sizeof(request));
    if(impact::NativeDeferredReactionRequested(descriptor.data()))return false;
    request=std::numeric_limits<float>::quiet_NaN();
    std::memcpy(descriptor.data()+0x6c,&request,sizeof(request));
    if(impact::NativeDeferredReactionRequested(descriptor.data()))return false;
    request=std::numeric_limits<float>::infinity();
    std::memcpy(descriptor.data()+0x6c,&request,sizeof(request));
    if(impact::NativeDeferredReactionRequested(descriptor.data()))return false;
    return !impact::NativeDeferredReactionRequested(nullptr);
}
constexpr bool ReceiptImpactTests(){
    impact::Feedback witness{};
    witness.stabilityBefore=witness.stabilityAfter=70;
    witness.stabilityCap=100;
    witness.stabilityObserved=true;
    witness.receiptStabilityEligible=true;
    if(impact::ReceiptStability(witness,70,100,30,false)!=40)return false;
    if(impact::ReceiptStability(witness,70,100,120,false)!=-50)return false;
    if(impact::ReceiptStability(witness,69,100,30,false)!=69||
       impact::ReceiptStability(witness,70,101,30,false)!=70||
       impact::ReceiptStability(witness,70,100,30,true)!=70||
       impact::ReceiptStability(witness,70,100,0,false)!=70)return false;
    witness.stabilityRecovered=true;
    if(impact::ReceiptStability(witness,70,100,30,false)!=70)return false;
    witness.stabilityRecovered=false;witness.calculatedImpact=30;
    if(impact::ReceiptStability(witness,70,100,30,false)!=70)return false;
    witness.calculatedImpact=0;witness.stabilityAfter=40;
    if(impact::ReceiptStability(witness,40,100,30,false)!=40)return false;
    witness.stabilityAfter=70;witness.receiptStabilityEligible=false;
    return impact::ReceiptStability(witness,70,100,30,false)==70;
}
static_assert(ReceiptImpactTests());
static_assert(impact::CrossedBalance(10,0,100)&&impact::CrossedBalance(10,-50,100));
static_assert(!impact::CrossedBalance(0,-20,100)&&!impact::CrossedBalance(10,1,100));
int main(){
    if(!CombatStatePacketTests())return 8;
    if(!NativeHitContextTests())return 9;
    if(!NativeDeferredReactionContextTests())return 10;
    using namespace dsr::network_animation;
    std::array<int,123> snapshot{};snapshot.fill(-1);
    snapshot[1]=100;snapshot[57]=0;snapshot[8]=3000;
    ActionBatch actions{};ActionEvent event{0,1,3000,0,3000,100,1000,20,0,0,100,1000};
    std::copy(event.begin(),event.end(),actions.begin());
    auto source=mcg::RecoverSource(snapshot,0,actions,0,0,20,{});
    if(!source.Active()||source.elapsed!=100)return 1;
    if(mcg::RecoverSource(snapshot,0,actions,0,1,20,{}).Active())return 2;
    if(mcg::RecoverSource(snapshot,0,actions,1,0,20,{}).Active())return 3;
    if(mcg::RecoverSource(snapshot,0,actions,0,0,140,{}).Active())return 4;
    if(mcg::RecoverSource(snapshot,0,actions,0,0,20,Swing(1,200)).Active())return 5;
    snapshot[113]=990;snapshot[116]=6;
    if(mcg::RecoverSource(snapshot,0,actions,0,0,20,{}).Active())return 6;
    snapshot[113]=-1;snapshot[108]=3001;snapshot[109]=0;
    if(mcg::RecoverSource(snapshot,0,actions,0,0,20,{}).Active())return 7;
    return 0;
}
