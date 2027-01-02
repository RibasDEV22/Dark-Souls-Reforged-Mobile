#pragma once
#include <cstdint>
#include <cstddef>
#include <vector>
#include "runtime/mimic_invasion.h"

namespace dsr::session_save {
using Role=player_mimic::invasion::Role;
enum class Kind : uint8_t { Character, Inventory, Reward, Boss, Miniboss, UniqueItem, Shortcut, Npc, World, Checkpoint, Phantom, Unknown };
enum class Origin : uint8_t { InitialSnapshot, Reconstruction, Replay, Live };
constexpr bool Guest(Role role){return role==Role::Ally||role==Role::Invader;}
constexpr bool Allows(Role role, Kind kind){
    if(!Guest(role))return false;
    switch(kind){
    case Kind::Character: case Kind::Inventory: case Kind::Reward: return true;
    case Kind::Boss: case Kind::Miniboss: case Kind::UniqueItem:
    case Kind::Shortcut: case Kind::Npc: return role==Role::Ally;
    default: return false;
    }
}
// Only authenticated, classified live events, after this specific admission.
// Snapshot/reconstruction/replay are not personal progress. This is a
// policy/validation layer, not an SL2 writer or native event classifier.
struct Event {
    uint64_t session=0, sequence=0;
    uint32_t map=0, id=0;
    Kind kind=Kind::Unknown;
    Origin origin=Origin::InitialSnapshot;
    bool confirmed=false;
};
struct Admission {
    Role role=Role::Offline;
    uint64_t session=0, cut=0;
    uint32_t slot=0;
    bool Valid()const{return Guest(role)&&session&&slot>=1&&slot<=10;}
    bool Eligible(const Event& event)const{
        return Valid()&&event.session==session&&event.sequence>cut&&event.id&&event.confirmed&&
            event.origin==Origin::Live&&Allows(role,event.kind);
    }
};
class Journal {
    Admission admission_;
    uint64_t last_=0;
    std::vector<Event> events_;
public:
    static constexpr size_t kMaxEvents=16384;
    explicit Journal(Admission admission):admission_(admission),last_(admission.cut){}
    bool Append(const Event& event){
        // Use the authoritative ordered stream. A gap must be recovered by
        // its transport, not guessed from wall-clock time or local flags.
        if(!admission_.Eligible(event)||event.sequence<=last_||events_.size()>=kMaxEvents)return false;
        events_.push_back(event);last_=event.sequence;return true;
    }
    const std::vector<Event>& Events()const{return events_;}
};
}
