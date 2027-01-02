#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstddef>
#include <string>
#include <tuple>

namespace dsr::entity_lab {
constexpr int ReserveCount=4;
enum class BatchAction:int {Defeat=1,Clear=2};
constexpr bool ValidBatchAction(int action){
    return action==int(BatchAction::Defeat)||action==int(BatchAction::Clear);
}
// Manual clear skips the death grace, never native unload or identity checks.
constexpr bool RetirementDue(bool manual,bool eligible,bool elapsed,bool hookReady){
    return hookReady&&(manual||(eligible&&elapsed));
}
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
constexpr int TeamEnemyHostile=-2; // UI intent, never a native TeamType
constexpr int NativeTeamCount=19;
constexpr int NativeRelationBytes=NativeTeamCount*NativeTeamCount;
constexpr std::array<int,3> PlayerAllies{1,2,4};
constexpr std::array<int,4> EnemyAllyCandidates{12,1,2,4};
constexpr bool NormalPlayerTeam(int t){return t==1||t==2||t==4;}
struct EnemyAllyTeam {int team=-1;bool bosses=false;};
inline bool NativeRelationShape(const uint8_t* attack,const uint8_t* hostile){
    if(!attack||!hostile)return false;
    for(int i=0;i<NativeRelationBytes;++i)if(attack[i]>1||hostile[i]>1)return false;
    // Same exact-build anchor already used by the native invasion policy.
    for(int a:{1,2,3,4})for(int b:{1,2,3,4}){
        const uint8_t expected=uint8_t((a==3)!=(b==3));
        if(attack[a*NativeTeamCount+b]!=expected||hostile[a*NativeTeamCount+b]!=expected)return false;
    }
    return true;
}
inline bool MutualRelation(const uint8_t* attack,const uint8_t* hostile,int a,int b,bool expected){
    return attack[a*NativeTeamCount+b]==expected&&hostile[a*NativeTeamCount+b]==expected&&
           attack[b*NativeTeamCount+a]==expected&&hostile[b*NativeTeamCount+a]==expected;
}
inline EnemyAllyTeam SelectEnemyAlly(const uint8_t* attack,const uint8_t* hostile){
    if(!NativeRelationShape(attack,hostile))return {};
    EnemyAllyTeam ordinaryOnly;
    // Prefer the dedicated native candidate 12, but never assume its
    // semantics: the loaded attack AND hostility cells must prove them.
    for(int team:EnemyAllyCandidates){
        bool friendly=MutualRelation(attack,hostile,team,team,false);
        for(int ally:PlayerAllies)friendly&=MutualRelation(attack,hostile,team,ally,false);
        if(!friendly||!MutualRelation(attack,hostile,team,6,true))continue;
        if(MutualRelation(attack,hostile,team,7,true))return {team,true};
        if(ordinaryOnly.team<0)ordinaryOnly={team,false};
    }
    return ordinaryOnly;
}
inline bool ValidShadowLayout(int slots,int base,int parts,int models){
    return slots>0&&slots<=MaxSlots-ReserveCount&&base>=0&&parts>=slots&&base<=parts-slots&&
        parts<=MaxParts-ReserveCount&&models>=0&&models<=MaxParts-ModelReserveCount;
}
inline size_t ShadowHeaderBytes(int rows){return 0x18+size_t(rows+ReserveCount+1)*8;}
inline size_t ShadowCategoryBytes(int slots){return size_t(slots+ReserveCount)*8;}
inline bool ValidTeam(int t){return t==TeamEnemyHostile||t==TeamDefault||t==0||t==1||t==6||t==13;}
inline bool ValidNativeTeam(int t){return t==0||t==1||t==2||t==4||t==6||t==12||t==13;}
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
// NPC_PARAM_ST.npcType is the original per-variant classification.
constexpr int NpcTypeUnknown=-1;
constexpr bool ValidNpcType(int t){return t>=0&&t<=5;}
struct Variant {
    std::string model,path,label,partPath,name;
    int32_t nameId=-1, npcType=NpcTypeUnknown, entityId=-1, noRespawn=-1;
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
