#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <cmath>

namespace dsr::player_mimic::combat::impact {
// FUN_71002D8388 allocates a 0x1B0-byte, 16-byte-aligned block,
// stores its pointer at actor+0x268, then copies 0x1AA descriptor bytes.
inline constexpr std::size_t kNativeHitContextBytes=0x1AA;
inline constexpr std::size_t kNativeHitContextAllocationBytes=0x1B0;
constexpr bool NativeHitContextPointerValid(uintptr_t address) noexcept {
    return address!=0&&(address&uintptr_t(0xF))==0;
}
static_assert(kNativeHitContextBytes<=kNativeHitContextAllocationBytes);
struct alignas(16) NativeHitContext {
    std::array<std::byte,kNativeHitContextBytes> storage{};
    bool captured=false;
    bool Capture(const void* source){
        if(!source)return false;
        std::memcpy(storage.data(),source,storage.size());
        captured=true;
        return true;
    }
    bool Valid()const{return captured;}
    const void* Data()const{return captured?storage.data():nullptr;}
};
static_assert(alignof(NativeHitContext)>=16);
// FUN_71002D8388 defers HitEffects/HitReaction when (int)descriptor[0x6C] >= 1.
// The native descriptor stores this field as a float at byte offset 0x6C.
inline bool NativeDeferredReactionRequested(const void* descriptor) noexcept {
    if(!descriptor)return false;
    float value=0.f;
    std::memcpy(&value,static_cast<const std::byte*>(descriptor)+0x6c,sizeof(value));
    return std::isfinite(value)&&value>=1.f&&value<=10000000.f&&
        static_cast<int32_t>(value)>=1;
}
// FUN_71002D9428 only calls the native receiver when any of descriptor[0..3]
// is positive. Mirror that native gate before sending a contact to the local actor.
inline bool NativeHitReactionInputsPresent(const void* descriptor) noexcept {
    if(!descriptor)return false;
    for(std::size_t i=0;i<4;++i){
        float value=0.f;
        std::memcpy(&value,static_cast<const std::byte*>(descriptor)+i*sizeof(float),sizeof(value));
        if(std::isfinite(value)&&value>0.f)return true;
    }
    return false;
}
// This describes a confirmed local HP change. The amount is useful for
// presentation intensity, but is not evidence of a particular reaction clip.
enum class Route : uint8_t { Ordinary, Paired };
// The native calculation writes integral-valued floats for both HP and
// impact. Neither word uses the integer bit representation of the value.
inline int32_t CalculatedAmount(float amount){
    return std::isfinite(amount)&&amount>=1.f&&amount<=10000000.f?int32_t(amount):0;
}
enum class Stage : uint8_t { Effects=1, Impulse=2, Reaction=4 };
struct Feedback {
    int32_t calculatedImpact=0,stabilityBefore=0,stabilityAfter=0;
    int32_t reactionTrack=-1,reactionSlot=-1,reactionToken=-1;
    uint8_t stages=0;
    bool stabilityRecovered=false,hpRecovered=false;
    // Local-only witness from an authorized ordinary native Apply.
    // A remote receipt may fill a missing amount, not replace native state.
    int32_t stabilityCap=-51;
    bool stabilityObserved=false,receiptStabilityEligible=false;
    constexpr void Mark(Stage stage){stages|=uint8_t(stage);}
    constexpr bool Dispatched(Stage stage)const{return (stages&uint8_t(stage))!=0;}
    constexpr bool HasReactionTrack()const{return reactionTrack>=0&&reactionSlot>=0&&reactionSlot<29&&reactionToken>=0;}
    constexpr bool HasPresentationEvidence()const{
        return calculatedImpact>0||stabilityBefore!=stabilityAfter||stabilityRecovered||
            HasReactionTrack()||stages!=0||stabilityObserved;
    }
};
// Native stability is signed and clamps at -50 and the actor's cap.
// Never repeat a write that the native application has already made.
constexpr int32_t MissingStability(bool authorized,bool suppressed,int32_t before,int32_t after,
                                   int32_t cap,int32_t amount){
    if(!authorized||suppressed||amount<=0||amount>10000000||before!=after||
       cap<-50||cap>10000000||before<-50||before>cap)return after;
    const int64_t value=int64_t(before)-amount;
    return value<-50?-50:value>cap?cap:int32_t(value);
}
// The owner may fill an absent impact amount once, only with a local
// unsuppressed contact witness. Changed state (including regen, another
// impact, a cap change or native recovery) invalidates this opportunity.
constexpr int32_t ReceiptStability(const Feedback& witness,int32_t current,int32_t cap,int32_t amount,bool protectedNow){
    if(protectedNow||!witness.stabilityObserved||!witness.receiptStabilityEligible||
       witness.stabilityRecovered||witness.calculatedImpact!=0||witness.stabilityCap!=cap||
       witness.stabilityBefore!=witness.stabilityAfter||current!=witness.stabilityAfter)return current;
    return MissingStability(true,false,current,current,cap,amount);
}
constexpr bool CrossedBalance(int32_t before,int32_t after,int32_t cap){
    return cap>0&&before>0&&before<=cap&&after<=0&&after>=-50;
}
// Only protection bits corroborated by the native HP / reaction branches
// enter this online recovery gate. Other actor flags can describe ordinary
// animation, equipment or unrelated state.
constexpr bool ProtectedHp(uint32_t hpFlags,uint32_t targetFlags,bool worldProtected,
                           bool controllerProtected,bool descriptorProtected,bool effectProtected){
    return (hpFlags&((1u<<5)|(1u<<6)))||
           (targetFlags&((1u<<8)|(1u<<17)|(1u<<18)))||
           worldProtected||controllerProtected||descriptorProtected||effectProtected;
}
struct Change {
    int32_t before=0,after=0,maximum=0;
    constexpr bool Valid() const {
        return maximum>0&&maximum<=10000000&&before>0&&before<=maximum&&after>=0&&after<=before;
    }
    constexpr bool HasHpLoss() const {return Valid()&&after<before;}
    constexpr int32_t Loss() const {return HasHpLoss()?before-after:0;}
    constexpr int32_t IntensityPermille() const {
        return Valid()?int32_t((int64_t(Loss())*1000)/maximum):0;
    }
    constexpr bool Terminal() const {return HasHpLoss()&&after==0;}
};
// Optional presentation evidence captured on the recipient's own runtime.
// A peer packet cannot supply this token or a recipient clip.
struct PairVisual {
    int32_t source=-1,recipient=-1,slot=-1,token=-1,phase=-1;
    constexpr bool Valid() const {
        return source>=0&&recipient>=0&&(slot==12||slot==28)&&token>=0&&(phase==0||phase==1);
    }
    constexpr bool Matches(int32_t id,int32_t trackSlot,int32_t trackToken) const {
        return Valid()&&source==id&&slot==trackSlot&&token==trackToken;
    }
};
struct Event {
    uintptr_t recipient=0,recipientProfile=0,peer=0,peerProfile=0,manager=0;
    int32_t slot=-1,generation=0,map=0,key=0;
    uint64_t epoch=0;
    int64_t at=0;
    Route route=Route::Ordinary;
    int32_t pairedParameter=-1;
    Change change{};
    PairVisual visual{};
    uint64_t contactSerial=0;
    Feedback feedback{};
    int32_t receiptSequence=0,pairInstance=0,pairPhase=-1;
    constexpr bool CanRestorePair() const {
        return Valid()&&route==Route::Paired&&!change.Terminal()&&visual.Valid()&&
            (contactSerial!=0||(receiptSequence>0&&pairInstance>0));
    }
    constexpr bool Valid() const {
        return recipient&&recipientProfile&&peer&&peerProfile&&recipient!=peer&&manager&&
            slot>=0&&slot<5&&generation>0&&map>0&&at>0&&change.Valid()&&
            ((route==Route::Ordinary&&pairedParameter==-1)||(route==Route::Paired&&pairedParameter>=0))&&
            (change.HasHpLoss()||feedback.HasPresentationEvidence()||visual.Valid());
    }
    constexpr bool Fresh(int64_t now) const {return Valid()&&now>=at&&now-at<=350;}
    constexpr bool ContactFits(int64_t contactAt) const {return contactAt>0&&contactAt<=at&&at-contactAt<=350;}
};
// A bounded, one-shot handoff from the combat hook to the frame thread.
// Callers serialize access using the existing combat presentation mutex.
template<std::size_t Capacity=16> struct Journal {
    static_assert(Capacity>0);
    std::array<Event,Capacity> items{};
    std::size_t count=0;
    bool Push(const Event& e){
        if(!e.Valid())return false;
        // A full queue must not let expired presentation events starve fresh hits.
        std::size_t write=0;
        for(std::size_t i=0;i<count;++i){
            const auto& prior=items[i];
            if(prior.epoch==e.epoch&&prior.Fresh(e.at))items[write++]=prior;
        }
        for(std::size_t i=write;i<count;++i)items[i]={};
        count=write;
        if(count>=Capacity)return false;
        items[count++]=e;return true;
    }
    Journal Take(){auto result=*this;Clear();return result;}
    void Clear(){items={};count=0;}
    void RemoveSlot(int32_t slot){
        std::size_t write=0;
        for(std::size_t i=0;i<count;++i)if(items[i].slot!=slot)items[write++]=items[i];
        for(std::size_t i=write;i<count;++i)items[i]={};
        count=write;
    }
};
}
