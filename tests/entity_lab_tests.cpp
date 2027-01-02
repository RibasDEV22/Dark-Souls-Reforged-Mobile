#include "runtime/entity_lab/catalog_policy.h"
#include <cassert>
using namespace dsr::entity_lab;
int main(){
    assert(ValidBatchAction(1)&&ValidBatchAction(2)&&!ValidBatchAction(0)&&!ValidBatchAction(-1)&&!ValidBatchAction(3));
    assert(RetirementDue(true,false,false,true)); // explicit clear skips grace
    assert(!RetirementDue(true,false,false,false)); // no native lifecycle hook
    assert(!RetirementDue(false,true,false,true)); // normal death waits
    assert(!RetirementDue(false,false,true,true)); // live native actor
    assert(RetirementDue(false,true,true,true));
    assert(!CanRecycle(true,false,false,false)); // clear still cannot destroy loaded actor
    assert(ValidCount(1)&&ValidCount(2043)&&!ValidCount(2044)&&!ValidCount(0));
    assert(CanReservePassive(true,false)&&!CanReservePassive(true,true)&&!CanReservePassive(false,false));
    assert(CanReserveBeforeActors(12,0,false,true));
    assert(!CanReserveBeforeActors(12,1,false,true)&&!CanReserveBeforeActors(12,0,true,true));
    assert(!CanReserveBeforeActors(12,0,false,false)&&!CanReserveBeforeActors(0,0,false,true));
    // The device report's actual target layout, not the last neighboring cache.
    assert(ValidShadowLayout(174,100,1177,495));
    assert(!ValidShadowLayout(174,1004,1177,495));
    assert(!ValidShadowLayout(174,-1,1177,495));
    assert(!ValidShadowLayout(174,100,MaxParts,495));
    assert(!ValidShadowLayout(174,100,1177,MaxParts));
    assert(ShadowHeaderBytes(1177)==9480&&ShadowHeaderBytes(495)==4024);
    assert(ShadowCategoryBytes(174)==1424);
    assert(ModelReserveCount==36&&ModelShadowHeaderBytes(495)==4280);
    assert(!ValidShadowLayout(174,100,1177,MaxParts-35));
    std::array<bool,ReserveCount> occupied{};
    for(int i=0;i<4;++i){assert(FirstFree(occupied)==i);occupied[i]=true;}
    assert(FirstFree(occupied)==-1);
    assert(!CanRecycle(true,true,true,true)); // incremental backup
    assert(!CanRecycle(false,false,true,true)); // changed owner
    assert(!CanRecycle(true,false,false,false)); // still loaded
    assert(CanRecycle(true,false,false,true)&&CanRecycle(true,false,true,false));
    occupied[1]=false;
    assert(FirstFree(occupied)==1);occupied[1]=true;
    assert(FirstFree(occupied)==-1);
    assert(ModelName("c1234")&&!ModelName("c1/34")&&!ModelName("c12345"));
    assert(ValidTeam(-1)&&ValidTeam(13)&&ValidTeam(TeamEnemyHostile)&&!ValidTeam(5)&&!ValidTeam(19));
    assert(!ValidNativeTeam(TeamEnemyHostile)&&ValidNativeTeam(12)&&!ValidNativeTeam(5));
    // Simulated native matrices: prove both directions, player safety,
    // dedicated candidate preference, verified fallback, and malformed data.
    std::array<uint8_t,NativeRelationBytes> attack{},hostile{};
    auto relation=[&](int a,int b,uint8_t value){
        attack[a*NativeTeamCount+b]=attack[b*NativeTeamCount+a]=value;
        hostile[a*NativeTeamCount+b]=hostile[b*NativeTeamCount+a]=value;
    };
    for(int ally:PlayerAllies)relation(ally,3,1);
    assert(SelectEnemyAlly(attack.data(),hostile.data()).team==-1);
    relation(12,6,1);relation(12,7,1);
    auto selected=SelectEnemyAlly(attack.data(),hostile.data());
    assert(selected.team==12&&selected.bosses);
    relation(12,1,1);relation(1,6,1);
    selected=SelectEnemyAlly(attack.data(),hostile.data());
    assert(selected.team==1&&!selected.bosses);
    relation(1,7,1);assert(SelectEnemyAlly(attack.data(),hostile.data()).bosses);
    hostile[6*NativeTeamCount+1]=0;
    assert(SelectEnemyAlly(attack.data(),hostile.data()).team==-1);
    attack[0]=2;assert(!NativeRelationShape(attack.data(),hostile.data()));
    assert(ValidDistance(300)&&!ValidDistance(0)&&!ValidDistance(1001));
    assert(GlobalPart(60,12,300,11)==71&&GlobalPart(60,12,300,12)==300);
    assert(SlotFromPart(60,12,300,2,301)==13&&SlotFromPart(60,12,300,2,72)==-1);
    assert(SlotFromPart(60,12,300,2,302)==-1);
    assert(NativeKey(7,12)!=NativeKey(7,13)&&CompactKey(7,12)!=CompactKey(7,13));
    assert(ValidScriptCount(0,12,0)&&ValidScriptCount(14,12,2)&&!ValidScriptCount(15,12,2));
    assert(!ValidScriptCount(-1,12,0));
    assert(CatalogName(u"Original Name")=="Original Name");
    assert(CatalogName(u"?NpcName?").empty()&&CatalogName(u"   ").empty());
    assert(CatalogName(u"Nome\tA\nB")=="Nome A B");
    assert(CatalogName(u"\u00e9")=="\xc3\xa9");
    assert(CatalogName(u"\u65e5\u672c")=="\xe6\x97\xa5\xe6\x9c\xac");
    assert(CatalogName(u"\U0001f600")=="\xed\xa0\xbd\xed\xb8\x80");
    assert(CatalogName(std::u16string(1,char16_t(0xd800))).empty());
    Variant a,b;a.model=b.model="c1234";a.npc=100;b.npc=101;assert(a.Key()!=b.Key());
}
