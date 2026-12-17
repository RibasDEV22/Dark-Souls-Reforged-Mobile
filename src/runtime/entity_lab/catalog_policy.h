#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstddef>
#include <string>
#include <tuple>

namespace dsr::entity_lab {
constexpr int ReserveCount=4;
constexpr int ModelReserveCount=9*ReserveCount;
// Logical occupancy is independent of the native table high-water mark.
inline int FirstFree(const std::array<bool,ReserveCount>& occupied){
    for(int i=0;i<ReserveCount;++i)if(!occupied[i])return i;
    return -1;
}
inline size_t ModelShadowHeaderBytes(int rows){return 0x18+size_t(rows+ModelReserveCount+1)*8;}
inline bool CanRecycle(bool exactOwner,bool backup,bool absent,bool unloaded){
    return exactOwner&&!backup&&(absent||unloaded);
}
constexpr int MaxSlots=2047; // compact native slot key uses 11 bits
constexpr int MaxParts=32768;
constexpr int MaxCatalog=8192;
constexpr int TeamDefault=-1;
inline bool ValidShadowLayout(int slots,int base,int parts,int models){
    return slots>0&&slots<=MaxSlots-ReserveCount&&base>=0&&parts>=slots&&base<=parts-slots&&
        parts<=MaxParts-ReserveCount&&models>=0&&models<=MaxParts-ModelReserveCount;
}
inline size_t ShadowHeaderBytes(int rows){return 0x18+size_t(rows+ReserveCount+1)*8;}
inline size_t ShadowCategoryBytes(int slots){return size_t(slots+ReserveCount)*8;}
inline bool ValidTeam(int t){return t==TeamDefault||t==0||t==1||t==6||t==13;}
inline bool ValidDistance(int cm){return cm>=100&&cm<=1000;}
inline bool ValidCount(int n){return n>0&&n<=MaxSlots-ReserveCount;}
// Reserving hidden native storage must not depend on when the Java developer
// grant arrives; only the actual spawn command is authorization-gated.
inline bool CanReservePassive(bool installed,bool online){
    return installed&&!online;
}
inline bool CanReserveBeforeActors(int originalSlots,int first,bool registered,bool zeroEntries){
    return ValidCount(originalSlots)&&first==0&&!registered&&zeroEntries;
}
inline bool ModelName(const std::string& s){
    return s.size()==5&&(s[0]=='c'||s[0]=='C')&&
        std::all_of(s.begin()+1,s.end(),[](char c){return c>='0'&&c<='9';});
}
struct Variant {
    std::string model,path,label,partPath,name;
    int32_t nameId=-1;
    int32_t npc=-1,think=-1,human=-1,modelType=-1;
    uint32_t map=0;
    std::array<uint8_t,0x78> part{};
    std::array<uint8_t,0x20> modelHeader{};
    std::array<uint8_t,0x20> common{};
    std::array<uint8_t,0x60> specific{};
    auto Key()const{return std::tie(model,npc,think,human,modelType);}
};
// JNI NewStringUTF expects modified UTF-8: encode UTF-16 code units, not
// four-byte UTF-8 codepoints. Tabs/newlines may not escape the catalog row.
inline std::string CatalogName(const std::u16string& source){
    if(source.empty()||source==u"?NpcName?")return {};
    std::string result;
    for(size_t i=0;i<source.size();++i){
        uint16_t ch=source[i];
        if(ch<32||ch==127)ch=' ';
        if(ch>=0xd800&&ch<=0xdbff){
            if(i+1>=source.size()||source[i+1]<0xdc00||source[i+1]>0xdfff)return {};
        }else if(ch>=0xdc00&&ch<=0xdfff){
            if(!i||source[i-1]<0xd800||source[i-1]>0xdbff)return {};
        }
        if(ch<0x80)result+=char(ch);
        else if(ch<0x800){
            result+=char(0xc0|(ch>>6));result+=char(0x80|(ch&63));
        }else{
            result+=char(0xe0|(ch>>12));result+=char(0x80|((ch>>6)&63));result+=char(0x80|(ch&63));
        }
    }
    if(result.find_first_not_of(' ')==std::string::npos)return {};
    return result;
}
inline bool ValidScriptCount(int n,int originalSlots,int used){
    return n>=0&&originalSlots>=0&&used>=0&&n<=originalSlots+used;
}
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
