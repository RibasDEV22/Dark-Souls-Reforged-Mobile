#include "runtime/world_session_isolation.h"
#include "runtime/world_registry.h"
#include <cassert>
#include "runtime/session_save_policy.h"
#include "runtime/native_world_snapshot.h"
#include <array>
#include <vector>

static void Put(std::vector<uint8_t>& b,size_t at,uint32_t v){for(size_t i=0;i<4;++i)b[at+i]=uint8_t(v>>(8*i));}
static void TestNativeSnapshots(){
    using namespace dsr::native_world_snapshot;
    std::vector<uint8_t> infe(kInfeBytes);Put(infe,0,0x45464e49);Put(infe,4,0x00030001);Put(infe,8,12);
    Put(infe,12,0x140);Put(infe,16,2);Put(infe,20,0x30);
    Put(infe,24,0x140);Put(infe,28,0x00010002);Put(infe,32,0x170);
    Put(infe,36,0x80);Put(infe,40,0x00060002);Put(infe,44,0x2b0);
    assert(ValidateInfe(infe.data(),infe.size(),2,17,17));
    assert(!ValidateInfe(infe.data(),infe.size(),2,2,17));
    assert(!ValidateInfe(infe.data(),infe.size()-1,2,17,17));
    Put(infe,44,0xffffffff);assert(!ValidateInfe(infe.data(),infe.size(),2,17,17));
    std::vector<uint8_t> bitmap(8+14+12);Put(bitmap,0,0x43485220);Put(bitmap,4,0x10080300);
    Put(bitmap,8,0x0a010000);Put(bitmap,12,14);Put(bitmap,16,9);bitmap[20]=1;bitmap[21]=1;Put(bitmap,22,0xffffffff);
    auto lookup=[](uint32_t map){return map==0x0a010000?9u:0u;};
    assert(ValidateBitmap(bitmap.data(),bitmap.size(),BitmapKind::Character,lookup));
    assert(!ValidateBitmap(bitmap.data(),bitmap.size(),BitmapKind::Object,lookup));
    assert(!ValidateBitmap(bitmap.data(),bitmap.size()-1,BitmapKind::Character,lookup));
    bitmap[21]=2;assert(!ValidateBitmap(bitmap.data(),bitmap.size(),BitmapKind::Character,lookup));bitmap[21]=1;
    Put(bitmap,12,0xffffffff);assert(!ValidateBitmap(bitmap.data(),bitmap.size(),BitmapKind::Character,lookup));
}
static void TestSessionPolicy(){
    using namespace dsr::session_save;
    Admission ally{Role::Ally,7,100,1}, invader{Role::Invader,7,100,1};
    Event e{7,101,0x0a010000,123,Kind::Boss,Origin::Live,true};
    assert(ally.Eligible(e)&&!invader.Eligible(e));
    e.kind=Kind::Inventory;assert(invader.Eligible(e));
    e.origin=Origin::InitialSnapshot;assert(!ally.Eligible(e)&&!invader.Eligible(e));
    e.origin=Origin::Live;e.sequence=100;assert(!ally.Eligible(e));e.sequence=101;
    Journal journal(invader);assert(journal.Append(e));assert(!journal.Append(e));
    e.sequence=102;e.kind=Kind::Shortcut;assert(!journal.Append(e));
    e.kind=Kind::Reward;e.session=8;assert(!journal.Append(e));e.session=7;
    assert(journal.Append(e)&&journal.Events().size()==2);
    assert(!Allows(Role::Invader,Kind::UniqueItem));assert(!Allows(Role::Ally,Kind::Checkpoint));
    assert(!Allows(Role::Ally,Kind::Phantom));assert(!Allows(Role::Offline,Kind::Character));
}
int main(){
    TestNativeSnapshots();TestSessionPolicy();
    using namespace dsr::world_isolation;
    Banks b{0x1000,0x3000,0x1000,0x1000};
    assert(b.Valid());assert(b.Classify(0x1100,0x80)==Region::Personal);
    assert(b.Classify(0x3100,0x80)==Region::Temporary);
    assert(b.Classify(0x1ff0,0x80)==Region::Invalid);
    assert(b.Classify(0x4000,1)==Region::Invalid);
    assert(b.Classify(UINTPTR_MAX,2)==Region::Invalid);
    Banks overlap{0x1000,0x1800,0x1000,0x1000};assert(!overlap.Valid());
    assert(!NativeWorldWritesAuthorized());
    using namespace dsr::world_registry;
    auto empty=Encode(0x0a010000,{});uint32_t map=0;std::vector<Row> rows;
    assert(empty.size()==2&&Decode(empty.data(),empty.size(),map,rows)&&rows.empty());
    SessionOverlay overlay;
    auto now=SessionOverlay::Clock::now();
    Row row{1011318,-1,kObjectOnly,-1,0,4,-1,-1};
    assert(overlay.Install(map,{row},now));
    assert(overlay.Fresh(map,now)&&!overlay.Fresh(map+1,now));
    assert(!overlay.Fresh(map,now+std::chrono::seconds(5)));
    assert(MatchingSample(empty,now,map,now+std::chrono::milliseconds(499)));
    assert(!MatchingSample(empty,now,map,now+std::chrono::milliseconds(500)));
    assert(!MatchingSample(empty,now,map+1,now));
    assert(!MatchingSample({},now,map,now));
    assert(overlay.RefreshIfSame(map,{row},now+std::chrono::seconds(1)));
    assert(overlay.Fresh(map,now+std::chrono::seconds(5)));
    auto changed=row;changed.animation=3;
    assert(!overlay.RefreshIfSame(map,{changed},now+std::chrono::seconds(2)));
    assert(!overlay.RefreshIfSame(map+1,{row},now+std::chrono::seconds(2)));
    assert(!overlay.Install(map,{row,row},now));
    assert(overlay.rows.size()==1);
    overlay.Clear();assert(!overlay.Fresh(map,now)&&overlay.rows.empty());
}
