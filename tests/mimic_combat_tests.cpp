#include "runtime/mimic_combat.h"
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
int main(){return 0;}
