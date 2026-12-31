#include "runtime/input_context.h"
#include "runtime/runtime.h"
#include "runtime/player_reader.h"
#include "hle/os/heap.h"
#include "common/log.h"
#if defined(_WIN32)
#include "common/virtual_memory.h"
#endif
#include <atomic>
#include <chrono>
#include <cstring>
#include <limits>
#include <mutex>

namespace dsr::input_context {
namespace {
std::atomic<bool> supported{false}, developer{false}, overlayMenu{false};
std::atomic<uint64_t> publication{0};
std::atomic_flag sampling=ATOMIC_FLAG_INIT;
std::atomic<uint32_t> lastSample{0};
uintptr_t moduleBase=0; size_t moduleSize=0;
uint32_t serial=0, priorSignature=0;
Kind priorKind=Kind::Unknown;
Navigation priorNav=Navigation::Adaptive;
unsigned priorReason=99;
std::mutex regionMutex;
Regions regionSnapshot{}, gameplayBaseline{};
uint32_t regionToken=0, regionTime=0;
bool baselineValid=false;
uint32_t Now(){
    using namespace std::chrono;
    return uint32_t(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
}
bool InRange(uintptr_t base,size_t size,uintptr_t p,size_t n){
    return p>=base && n<=size && p-base<=size-n;
}
template<class T> bool Read(uintptr_t base,size_t size,uintptr_t p,T& v) {
    if(!InRange(base,size,p,sizeof(T)) || p%alignof(T))return false;
    #if defined(_WIN32)
    return vm::ReadGuest(p,&v,sizeof(T));
    #else
    std::memcpy(&v,reinterpret_cast<const void*>(p),sizeof(T));
    return true;
    #endif
}
template<class T> bool Write(uintptr_t base,size_t size,uintptr_t p,const T& v) {
    if(!InRange(base,size,p,sizeof(T)) || p%alignof(T))return false;
    #if defined(_WIN32)
    return vm::WriteGuest(p,&v,sizeof(T));
    #else
    std::memcpy(reinterpret_cast<void*>(p),&v,sizeof(T));
    return true;
    #endif
}

// Lookup the active native menu group exactly as FUN_7100488cdc does.
// It is shared by routing (which decides ownership) and selection (which
// commits the selected index), so partial overlays only capture real hitboxes.
// Read the active native item group once and derive both the closest selectable
// item and the conservative envelope of all valid item rectangles. The latter
// is used only for outside-tap dismissal; it never changes the guest selection.
bool NativeTouchGeometryAt(float x,float y,uint32_t token,uint8_t& selected,Rect* surface,
                             bool includeAllGroups=false,bool* anyTargetHit=nullptr){
    selected=0xff;
    if(surface)*surface=Rect{};
    if(anyTargetHit)*anyTargetHit=false;
    if(!std::isfinite(x)||!std::isfinite(y)||x<0.f||y<0.f||x>1.f||y>1.f||
       !token||Current()!=token||!Menu(token)||
       !supported.load(std::memory_order_acquire))return false;

    uintptr_t heap=0,manager=0,table=0,head=0;
    size_t heapSize=0;
    hle::os::GuestHeapRange(&heap,&heapSize);
    if(!heap||!heapSize)return false;
    if(!Read(moduleBase,moduleSize,moduleBase+0x2309678,manager)||!manager||
       !InRange(heap,heapSize,manager,0x140)||(manager&7))return false;

    uint32_t pointerMode=0;
    uint8_t activeGroup=0xff;
    if(!Read(heap,heapSize,manager+0x13c,pointerMode)||
       !Read(moduleBase,moduleSize,moduleBase+0x23011d8,activeGroup))return false;

    if(!Read(moduleBase,moduleSize,moduleBase+0x2301308,table)||!table||
       !InRange(heap,heapSize,table,0x18)||(table&7)||
       !Read(heap,heapSize,table,head))return false;

    bool activeGroupFound=false,hasBounds=false,anyHit=false;
    Rect bounds{1.f,1.f,0.f,0.f};
    uintptr_t groupNode=head;
    for(size_t groups=0;groupNode&&groups<128;groups++){
        if(!InRange(heap,heapSize,groupNode,0x20)||(groupNode&7))return false;
        uintptr_t nextGroup=0,items=0;
        uint8_t groupId=0xff;
        if(!Read(heap,heapSize,groupNode,nextGroup)||
           !Read(heap,heapSize,groupNode+8,groupId)||
           !Read(heap,heapSize,groupNode+16,items))return false;
        const bool active=activeGroup!=0xff&&groupId==activeGroup;
        if(active)activeGroupFound=true;

        // Selection follows the game's active group only. For panel geometry,
        // include every valid item group belonging to the same live menu table;
        // inventories often split tabs, lists and action rows across groups.
        if(active||includeAllGroups){
            uintptr_t itemNode=items;
            bool found=false,foundExact=false;
            float bestDistance=std::numeric_limits<float>::infinity();
            float bestCenterDistance=std::numeric_limits<float>::infinity();
            for(size_t itemCount=0;itemNode&&itemCount<256;itemCount++){
                if(!InRange(heap,heapSize,itemNode,0x30)||(itemNode&7))return false;
                uintptr_t nextItem=0;
                uint8_t itemId=0xff;
                uint64_t minPair=0,maxPair=0;
                if(!Read(heap,heapSize,itemNode,nextItem)||
                   !Read(heap,heapSize,itemNode+8,itemId)||
                   !Read(heap,heapSize,itemNode+16,minPair)||
                   !Read(heap,heapSize,itemNode+24,maxPair))return false;

                float left=0,top=0,right=0,bottom=0;
                std::memcpy(&left,&minPair,sizeof(float));
                std::memcpy(&top,reinterpret_cast<const uint8_t*>(&minPair)+4,sizeof(float));
                std::memcpy(&right,&maxPair,sizeof(float));
                std::memcpy(&bottom,reinterpret_cast<const uint8_t*>(&maxPair)+4,sizeof(float));
                if(itemId<0x80&&std::isfinite(left)&&std::isfinite(top)&&
                   std::isfinite(right)&&std::isfinite(bottom)&&right>=left&&bottom>=top){
                    // Only rectangles intersecting the normalized screen can
                    // contribute to the panel envelope. Clamp partial bleed.
                    if(right>=0.f&&bottom>=0.f&&left<=1.f&&top<=1.f){
                        const float l=std::clamp(left,0.f,1.f);
                        const float t=std::clamp(top,0.f,1.f);
                        const float r=std::clamp(right,0.f,1.f);
                        const float b=std::clamp(bottom,0.f,1.f);
                        if(r-l>=0.002f&&b-t>=0.002f){
                            if(!hasBounds){bounds={l,t,r,b};hasBounds=true;}
                            else{
                                bounds.l=std::min(bounds.l,l);bounds.t=std::min(bounds.t,t);
                                bounds.r=std::max(bounds.r,r);bounds.b=std::max(bounds.b,b);
                            }
                        }
                    }
                    const bool exact=TouchRectContains(x,y,left,top,right,bottom);
                    const bool expanded=exact||TouchRectContainsExpanded(x,y,left,top,right,bottom);
                    if(includeAllGroups&&expanded)anyHit=true;
                    if(active&&expanded){
                        const float distance=TouchRectDistanceSquared(x,y,left,top,right,bottom);
                        const float center=TouchRectCenterDistanceSquared(x,y,left,top,right,bottom);
                        const bool better=!found||(exact&&!foundExact)||
                            (exact==foundExact&&(distance<bestDistance||
                             (distance==bestDistance&&center<bestCenterDistance)));
                        if(better){
                            found=true;foundExact=exact;bestDistance=distance;
                            bestCenterDistance=center;selected=itemId;
                        }
                    }
                }
                itemNode=nextItem;
            }
        }
        if(!includeAllGroups&&active)break;
        groupNode=nextGroup;
    }
    if(!hasBounds||(!includeAllGroups&&!activeGroupFound)||Current()!=token)return false;

    // Recheck native ownership after traversing heap-linked menu nodes.
    uintptr_t managerAgain=0,tableAgain=0,headAgain=0;
    uint32_t modeAgain=0;
    uint8_t groupAgain=0xff;
    if(!Read(moduleBase,moduleSize,moduleBase+0x2309678,managerAgain)||managerAgain!=manager||
       !Read(heap,heapSize,manager+0x13c,modeAgain)||modeAgain!=pointerMode||
       !Read(moduleBase,moduleSize,moduleBase+0x23011d8,groupAgain)||groupAgain!=activeGroup||
       !Read(moduleBase,moduleSize,moduleBase+0x2301308,tableAgain)||tableAgain!=table||
       !Read(heap,heapSize,tableAgain,headAgain)||headAgain!=head||
       Current()!=token){
        selected=0xff;
        return false;
    }
    if(surface)*surface=bounds;
    if(anyTargetHit)*anyTargetHit=anyHit;
    return true;
}

bool NativeTouchTargetAt(float x,float y,uint32_t token,uint8_t& selected){
    Rect unused{};
    return NativeTouchGeometryAt(x,y,token,selected,&unused,false,nullptr)&&selected!=0xff;
}
void Publish(Kind kind,uint32_t sig,unsigned reason,uint32_t now,Navigation nav=Navigation::Adaptive){
    if(kind!=priorKind || sig!=priorSignature || nav!=priorNav){
        serial=(serial+1)&0x07ffffff;
        if(!serial)serial=1;
        priorKind=kind;priorSignature=sig;priorNav=nav;
    }
    uint32_t token=Encode(serial,kind,nav);
    publication.store((uint64_t(now)<<32)|token,std::memory_order_release);
    if(developer.load(std::memory_order_relaxed) && reason!=priorReason){
        LOGI("input-context","native context=%u reason=%u (0 valid, 1 unsupported, 2 heap, 3 manager, 4 override, 5 changed)",unsigned(kind),reason);
        priorReason=reason;
    }
}
}
void Configure(const Runtime& rt){
    supported.store(false,std::memory_order_release);
    publication.store(0,std::memory_order_release);
    moduleBase=rt.main.base();moduleSize=rt.main.size();
    serial=0;priorKind=Kind::Unknown;priorNav=Navigation::Adaptive;priorSignature=0;priorReason=99;
    lastSample.store(0);
    {std::lock_guard<std::mutex> lock(regionMutex);regionSnapshot={};gameplayBaseline={};regionToken=regionTime=0;baselineValid=false;}
    // Exact disassembly profile; never reuse addresses on a different build.
    supported.store(rt.main_nso.build_id_hex==player_reader::kSwitch100BuildId &&
        InRange(0,moduleSize,0x2309700,sizeof(uintptr_t)) &&
        InRange(0,moduleSize,0x2309678,sizeof(uintptr_t)) &&
        InRange(0,moduleSize,0x2301308,sizeof(uintptr_t)) &&
        InRange(0,moduleSize,0x23011d8,sizeof(uint8_t)) &&
        InRange(0,moduleSize,0x1b13940,sizeof(uint8_t)),std::memory_order_release);
}
void SetDeveloperAccess(bool allowed){developer.store(allowed,std::memory_order_relaxed);}
void Observe(){
    uint32_t now=Now();
    if(uint32_t(now-lastSample.load(std::memory_order_relaxed))<16)return;
    if(sampling.test_and_set(std::memory_order_acquire))return;
    struct Unlock{~Unlock(){sampling.clear(std::memory_order_release);}} unlock;
    if(uint32_t(now-lastSample.load(std::memory_order_relaxed))<16)return;
    lastSample.store(now,std::memory_order_relaxed);
    if(!supported.load(std::memory_order_acquire)){Publish(Kind::Unknown,0,1,now);return;}
    uintptr_t heap=0,manager=0,ov=0,again=0; size_t heapSize=0;
    hle::os::GuestHeapRange(&heap,&heapSize);
    if(!heap){Publish(Kind::Unknown,0,2,now);return;}
    if(!Read(moduleBase,moduleSize,moduleBase+0x2309678,manager) || !manager ||
       !InRange(heap,heapSize,manager,0x11a8) || (manager&7)){
        Publish(Kind::Unknown,0,3,now);return;
    }
    menu_swipe::State state{};
    // Guest heap is already committed. No /proc reads or guest calls from Android.
    // Only the relevant contiguous native table is copied, at most once per 16 ms.
    #if defined(_WIN32)
    if(!vm::ReadGuest(manager+0x30,state.words.data(),sizeof(state.words))){Publish(Kind::Unknown,0,3,now);return;}
    #else
    std::memcpy(state.words.data(),reinterpret_cast<const void*>(manager+0x30),sizeof(state.words));
    #endif
    uint8_t dialog=0;
    if(!Read(moduleBase,moduleSize,moduleBase+0x230656a,state.extra) ||
       !Read(moduleBase,moduleSize,moduleBase+0x23050f8,dialog)){
        Publish(Kind::Unknown,0,3,now);return;
    }
    // The active native pointer group is part of touch ownership. Changing
    // tabs/groups during a held finger must invalidate that gesture token.
    uint32_t pointerMode=0;
    uint8_t activeGroup=0xff;
    if(!Read(heap,heapSize,manager+0x13c,pointerMode) ||
       !Read(moduleBase,moduleSize,moduleBase+0x23011d8,activeGroup)){
        Publish(Kind::Unknown,0,3,now);return;
    }
    bool overrideKnown=Read(moduleBase,moduleSize,moduleBase+0x2309700,ov)&&ov&&
        InRange(heap,heapSize,ov,0x10)&&Read(heap,heapSize,ov+8,state.overrideValue);
    if(!Read(moduleBase,moduleSize,moduleBase+0x2309678,again)||again!=manager){
        Publish(Kind::Unknown,0,5,now);return;
    }
    if(overrideKnown && (!Read(moduleBase,moduleSize,moduleBase+0x2309700,again)||again!=ov)){
        Publish(Kind::Unknown,0,5,now);return;
    }
    {
        uint32_t modeAgain=0;
        uint8_t groupAgain=0xff;
        if(!Read(heap,heapSize,manager+0x13c,modeAgain)||modeAgain!=pointerMode||
           !Read(moduleBase,moduleSize,moduleBase+0x23011d8,groupAgain)||groupAgain!=activeGroup){
            Publish(Kind::Unknown,0,5,now);return;
        }
    }
    // The title screen can keep a valid native item group while 0x43 pointer
    // mode is disabled. A live group is still menu ownership, not gameplay.
    Kind kind=Classify(state,overrideKnown,dialog!=0,activeGroup!=0xff);
    // Keep the title screen's fullscreen ownership while a native confirmation
    // or message box is layered over it. The transient dialog flag must not
    // turn the entire title surface back into gameplay controls.
    if(kind==Kind::Partial && priorKind==Kind::Fullscreen && activeGroup!=0xff &&
       state.words[8]!=8 && !(state.words[9]>=1 && state.words[9]<=4))
        kind=Kind::Fullscreen;
    // Signature uses presence of distinct dialog families, not selection indices.
    constexpr unsigned keys[]={2,3,0x15,0x13,0x165,0x3b,0x42,0x19,0x41,0x1a,0xb0,8,9,0x11,0x34};
    uint32_t sig=0;
    if(Menu(uint32_t(kind))){
        for(unsigned i=0;i<sizeof(keys)/sizeof(keys[0]);i++)
            if(state.words[keys[i]])sig|=1u<<i;
        if(dialog)sig|=1u<<15;
        // Do not include the current pointer group in the gesture signature.
        // Native menu navigation can switch groups while keeping the same
        // logical screen open; invalidating the token here dropped the tap
        // confirmation immediately after selecting an item.
    }
    if(developer.load(std::memory_order_relaxed) && (kind!=priorKind||sig!=priorSignature))
        LOGI("input-context","focus=%u signature=%x start=%u talk=%u gesture=%u",unsigned(kind),sig,state.words[8],state.words[9],state.words[0x34]);
    Publish(kind,sig,overrideKnown?0:4,now,Menu(uint32_t(kind))?Profile(state,dialog!=0):Navigation::Adaptive);
}
void SetOverlayMenu(bool open){overlayMenu.store(open,std::memory_order_release);}
bool OverlayMenu(){return overlayMenu.load(std::memory_order_acquire);}
uint32_t Current(){
    auto p=publication.load(std::memory_order_acquire);
    return p && Fresh(Now(),uint32_t(p>>32))?uint32_t(p):0;
}
uint32_t Route(float x,float y){
    if(!std::isfinite(x)||!std::isfinite(y)||x<0||y<0||x>1||y>1)return 0;
    const uint32_t token=Current();
    if(Type(token)==Kind::Fullscreen)return token;
    if(Type(token)!=Kind::Partial)return 0;

    const Navigation navigation=NavigationOf(token);
    // Large tab/grid interfaces own the full touch surface. Their controls are
    // visually occluded by the game UI and navigation is provided by tap/swipe.
    if(FullSurface(navigation))return token;

    // Prefer the game's exact hitboxes for every native menu, including
    // ordinary message boxes. Only NPC/entity Talk gets the expanded lower
    // conversation-advance zone when no native item hitbox claims the point.
    uint8_t nativeTarget=0xff;
    if(NativeTouchTargetAt(x,y,token,nativeTarget))return token;
    if(navigation==Navigation::Dialog)return DialogTouchZone(x,y)?token:0;

    std::lock_guard<std::mutex> lock(regionMutex);
    if(Current()!=token)return 0;
    if(regionToken==token && Fresh(Now(),regionTime) && regionSnapshot.count)
        return regionSnapshot.Hit(x,y)?token:0;
    // No trustworthy region sample: fail open to gameplay instead of letting
    // a small/unknown partial overlay consume the entire screen.
    return 0;
}

// The original Switch menu pointer path uses DAT_7102301308 as a linked list
// of groups and rectangular item hitboxes. FUN_7100488cdc performs this exact
// bounds lookup, then FUN_71004870a8 consumes DAT_7101b13940 as the selected item.
// We mirror only the memory-safe lookup and publish that existing one-byte
// selection channel; no menu structures are allocated or rewritten.
bool SelectTouchTarget(float x,float y,uint32_t expectedToken){
    uint8_t selected=0xff;
    if(!NativeTouchTargetAt(x,y,expectedToken,selected))return false;
    // The shared lookup has already revalidated table/group/context. Recheck
    // the context once more immediately before publishing the original game
    // selection byte, so a screen transition cannot consume a stale target.
    if(Current()!=expectedToken)return false;
    return Write(moduleBase,moduleSize,moduleBase+0x1b13940,selected);
}

bool OutsideNativeSurface(float x,float y,uint32_t expectedToken){
    if(!OutsideDismissible(expectedToken)||Current()!=expectedToken)return false;
    uint8_t selected=0xff;
    Rect bounds{};
    bool anyTargetHit=false;
    // Use all item groups to reconstruct the visible surface, while retaining
    // the active group for exact selection. This survives inventory/tab screens
    // whose focus group contains only one row or temporarily has no active ID.
    if(!NativeTouchGeometryAt(x,y,expectedToken,selected,&bounds,true,&anyTargetHit))return false;
    // Never dismiss on a live item, including a hitbox in a secondary group.
    if(anyTargetHit)return false;
    return OutsideSurfaceAt(x,y,bounds)&&Current()==expectedToken;
}

void PublishRegions(uint32_t token,const Regions& regions){
    if(!token || Current()!=token)return;
    std::lock_guard<std::mutex> lock(regionMutex);
    if(Current()!=token)return;
    if(Type(token)==Kind::Gameplay){
        if(regions.count){gameplayBaseline=regions;baselineValid=true;}
        return;
    }
    if(Type(token)!=Kind::Partial)return;
    regionSnapshot=baselineValid?Difference(regions,gameplayBaseline):regions;
    regionToken=token;regionTime=Now();
}
}
