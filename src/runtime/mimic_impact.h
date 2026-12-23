#pragma once
#include <array>
#include <cstddef>
#include <cstdint>

namespace dsr::player_mimic::combat::impact {
// This describes a confirmed local HP change. The amount is useful for
// presentation intensity, but is not evidence of a particular reaction clip.
enum class Route : uint8_t { Ordinary, Paired };
struct Change {
    int32_t before=0,after=0,maximum=0;
    constexpr bool Valid() const {
        return maximum>0&&maximum<=10000000&&before>0&&before<=maximum&&after>=0&&after<before;
    }
    constexpr int32_t Loss() const {return Valid()?before-after:0;}
    constexpr int32_t IntensityPermille() const {
        return Valid()?int32_t((int64_t(Loss())*1000)/maximum):0;
    }
    constexpr bool Terminal() const {return Valid()&&after==0;}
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
    constexpr bool CanRestorePair() const {return Valid()&&route==Route::Paired&&!change.Terminal()&&visual.Valid()&&contactSerial!=0;}
    constexpr bool Valid() const {
        return recipient&&recipientProfile&&peer&&peerProfile&&recipient!=peer&&manager&&
            slot>=0&&slot<5&&generation>0&&map>0&&at>0&&change.Valid()&&
            ((route==Route::Ordinary&&pairedParameter==-1)||(route==Route::Paired&&pairedParameter>=0));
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
        if(!e.Valid()||count>=Capacity)return false;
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
