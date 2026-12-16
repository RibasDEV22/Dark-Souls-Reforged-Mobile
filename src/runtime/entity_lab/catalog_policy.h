#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <tuple>

namespace dsr::entity_lab {
constexpr int ReserveCount=4;
constexpr int MaxSlots=2047; // compact native slot key uses 11 bits
constexpr int MaxParts=32768;
constexpr int MaxCatalog=8192;
constexpr int TeamDefault=-1;
inline bool ValidTeam(int t){return t==TeamDefault||t==0||t==1||t==6||t==13;}
inline bool ValidDistance(int cm){return cm>=100&&cm<=1000;}
inline bool ValidCount(int n){return n>0&&n<=MaxSlots-ReserveCount;}
inline bool ModelName(const std::string& s){
    return s.size()==5&&(s[0]=='c'||s[0]=='C')&&
        std::all_of(s.begin()+1,s.end(),[](char c){return c>='0'&&c<='9';});
}
struct Variant {
    std::string model,path,label,partPath;
    int32_t npc=-1,think=-1,human=-1,modelType=-1;
    uint32_t map=0;
    std::array<uint8_t,0x78> part{};
    std::array<uint8_t,0x20> modelHeader{};
    std::array<uint8_t,0x20> common{};
    std::array<uint8_t,0x60> specific{};
    auto Key()const{return std::tie(model,npc,think,human,modelType);}
};
inline uint32_t NativeKey(int group,int slot){
    return 0x10000000u|(uint32_t(group)&63u)<<14|(uint32_t(slot)&0x3fffu);
}
inline uint16_t CompactKey(int group,int slot){return uint16_t((group&31)<<11|(slot&2047));}
// Lab parts are appended to the global table; original category positions never move.
inline int GlobalPart(int originalBase,int originalSlots,int originalParts,int slot){
    return slot<originalSlots?originalBase+slot:originalParts+(slot-originalSlots);
}
inline int SlotFromPart(int originalBase,int originalSlots,int originalParts,int used,int part){
    if(part>=originalBase&&part<originalBase+originalSlots)return part-originalBase;
    if(part>=originalParts&&part<originalParts+used)return originalSlots+part-originalParts;
    return -1;
}
}
