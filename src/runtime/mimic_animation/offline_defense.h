#pragma once
#include <array>
#include <cstddef>

namespace dsr::player_mimic::animation {
// A session-local catalogue learned from explicitly labelled native actions.
// Slot and request must both match. No guessed animation IDs are accepted.
struct DefenseKey {
    int slot=-1, request=-1;
    constexpr bool Valid() const {return (slot==0||slot==14)&&request>=0&&request<=0xffffff;}
    constexpr bool operator==(const DefenseKey&) const = default;
};
struct DefenseSet {
    std::array<DefenseKey,12> keys{};
    size_t count=0;
    bool Contains(DefenseKey k) const {
        for(size_t i=0;i<count;++i)if(keys[i]==k)return true;
        return false;
    }
    void Add(DefenseKey k){
        if(k.Valid()&&!Contains(k)&&count<keys.size())keys[count++]=k;
    }
};
struct DefenseCatalog {
    DefenseSet guard,parry;
    bool Contains(DefenseKey k)const{return guard.Contains(k)||parry.Contains(k);}
};
} // namespace dsr::player_mimic::animation
