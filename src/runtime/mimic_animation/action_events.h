#pragma once
#include <array>
#include <algorithm>
#include <cstdint>
#include <cstddef>

namespace dsr::network_animation {
// Fixed-width, value-only extension. No native pointers, state indices or
// arbitrary flags. Three recent observations survive coalesced pose packets.
inline constexpr size_t kActionEventWords=12;
inline constexpr size_t kActionEventCount=3;
inline constexpr size_t kActionBatchWords=kActionEventWords*kActionEventCount;
using ActionBatch=std::array<int32_t,kActionBatchWords>;
using ActionEvent=std::array<int32_t,kActionEventWords>;
enum ActionField { Layer, Token, Clip, Slot, Request, Time, Duration, Age, Grip, Kind, Blend, Rate };
constexpr bool OrdinaryAttack(int id){
    if(id<0||id>0xffffff)return false;
    const int suffix=id%10000,hand=suffix/1000,action=suffix%1000;
    if(hand<3||hand>5)return false;
    switch(action){
        case 0:case 1:case 2:case 5:case 6:case 7:
        case 100:case 105:case 300:case 301:case 305:case 306:
        case 310:case 315:case 500:case 505:case 600:case 605:
        case 640:case 645:case 900:case 905:return true;
        default:return false;
    }
}
constexpr bool ValidAction(const ActionEvent& e){
    return e[Layer]>=0&&e[Layer]<=1&&e[Token]>0&&OrdinaryAttack(e[Clip])&&
        e[Slot]==(e[Layer]==0?0:14)&&OrdinaryAttack(e[Request])&&
        e[Time]>=0&&e[Duration]>35&&e[Duration]<=120000&&e[Time]<e[Duration]-35&&
        e[Age]>=0&&e[Age]<=300&&e[Grip]>=0&&e[Grip]<=3&&
        e[Kind]>=0&&e[Kind]<=2&&e[Blend]>=0&&e[Blend]<=1000&&e[Rate]>=0&&e[Rate]<=4000;
}
inline ActionEvent EventAt(const ActionBatch& b,size_t i){
    ActionEvent e{};if(i>=kActionEventCount)return e;std::copy_n(b.begin()+i*kActionEventWords,kActionEventWords,e.begin());return e;
}
constexpr bool FreshActionEvent(const ActionEvent& e,int64_t sampleAge){
    return ValidAction(e)&&sampleAge>=0&&sampleAge<=300&&sampleAge+e[Age]<=300&&
        int64_t(e[Time])+e[Age]+sampleAge<e[Duration]-35;
}
// Shared raw-action correlation: a journal cannot override a different
// requested clip, grip or resolved layer identity.
template<class Snapshot>
constexpr bool MatchesRawAction(const ActionEvent& e,const Snapshot& s,int currentGrip,int64_t sampleAge,bool repeat){
    if(!FreshActionEvent(e,sampleAge)||repeat||s[1]<=0||s[57]<0||
       currentGrip!=s[57]||e[Grip]!=s[57]||s[8+e[Slot]]!=e[Request])return false;
    const int iw=e[Layer]==0?108:111;
    return s[iw]<0||(s[iw]==e[Clip]&&s[iw+1]==e[Slot]);
}
constexpr bool SameAction(const ActionEvent& e,int layer,int token,int id,int slot,int raw,int grip){
    return ValidAction(e)&&e[Layer]==layer&&e[Token]==token&&e[Clip]==id&&
        e[Slot]==slot&&e[Request]==raw&&e[Grip]==grip;
}
} // namespace dsr::network_animation
