#include "runtime/mimic_combat.h"
#include "runtime/mimic_combat_guard.h"
using namespace dsr::player_mimic::combat;
static_assert(LocalAuthority(false,false,false)==HitAuthority::None);
static_assert(LocalAuthority(false,true,true)==HitAuthority::Host);
static_assert(LocalAuthority(false,true,false)==HitAuthority::Client);
static_assert(LocalAuthority(true,false,false)==HitAuthority::Offline);
static_assert(LocalAuthority(true,true,true)==HitAuthority::Offline);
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
int main(){return 0;}
