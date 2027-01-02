#pragma once
#include <array>
#include <cstdint>
#include <cstddef>
#include <cmath>
#include <algorithm>
#include "runtime/menu_swipe_state.h"

namespace dsr::input_context {
enum class Kind : uint32_t { Unknown=0, Gameplay=1, Partial=2, Fullscreen=3 };
constexpr Kind Classify(const menu_swipe::State& s, bool overrideKnown, bool dialogFlag,
                           bool nativeMenuActive=false) {
    // Native fullscreen query main+0x5814bc; if the optional override
    // object isn't initialized, positive table evidence remains useful.
    if (menu_swipe::Fullscreen(s)) return Kind::Fullscreen;
    const auto& w=s.words;
    // Preserve known partial surfaces before applying the conservative fallback.
    // StartTab (8), Talk (9), YesNoMsgbox (0x11), Gesture (0x34).
    if (w[8]==8 || (w[9]>=1 && w[9]<=4) || w[0x11] || dialogFlag || w[0x34])
        return Kind::Partial;
    // A live native item group is useful fallback evidence only when the
    // optional fullscreen override is unavailable. After leaving the title,
    // the game may retain the last group briefly; when the override is known,
    // trust its current state instead of keeping gameplay controls hidden.
    if (nativeMenuActive && !overrideKnown) return Kind::Fullscreen;
    return overrideKnown ? Kind::Gameplay : Kind::Unknown;
}
enum class Navigation : uint32_t { Adaptive=0, Tabs=1, Dialog=2, Grid=3 };
constexpr Navigation Profile(const menu_swipe::State& s,bool dialogFlag){
    const auto& w=s.words;
    // NPC Talk, Yes/No message boxes and ordinary game message boxes all need
    // a dialog route. Route() still prefers the game's native item hitboxes;
    // the touch band is only the fallback when that table has no target.
    if(w[9]>=1 && w[9]<=4)return Navigation::Dialog;
    if(w[0x11] || dialogFlag)return Navigation::Dialog;
    if(w[8]==8 && !menu_swipe::Fullscreen(s))return Navigation::Tabs;
    // FrpgMenuDlgEquip owns menu table slot 3. Keep its two axes precise.
    if(w[3])return Navigation::Grid;
    return Navigation::Adaptive;
}
constexpr Kind Type(uint32_t token) { return Kind(token&3); }
constexpr Navigation NavigationOf(uint32_t token){return Navigation((token>>2)&3);}
constexpr bool FullSurface(Navigation nav) { return nav==Navigation::Tabs || nav==Navigation::Grid; }
// Outside-tap dismissal is limited to screens that own the full touch surface.
// Compact dialogues must keep their own cancel/confirm semantics.
constexpr bool OutsideDismissible(uint32_t token) {
    const Kind kind=Type(token);
    const Navigation nav=NavigationOf(token);
    // A modal dialog layered over a fullscreen menu is not dismissible by
    // touching outside the underlying screen.
    return (kind==Kind::Fullscreen && nav!=Navigation::Dialog) ||
           (kind==Kind::Partial && FullSurface(nav));
}
constexpr bool MajorUi(uint32_t token) {
    const Kind kind=Type(token);
    return kind==Kind::Fullscreen || (kind==Kind::Partial &&
        (FullSurface(NavigationOf(token)) || NavigationOf(token)==Navigation::Dialog));
}
// Message boxes sit along the lower edge, while Yes/No and compact option
// panels can extend toward the center. Native hitboxes are always tested first.
constexpr bool DialogTouchZone(float x,float y) {
    return x>=0.015f && x<=0.985f && y>=0.30f && y<=0.995f;
}
constexpr bool TouchRectContains(float x,float y,float left,float top,float right,float bottom) {
    return x>=left && x<=right && y>=top && y<=bottom;
}
// Native menu hitboxes are often tighter than a finger contact patch.
// Use a modest screen-space expansion, then resolve overlaps by nearest
// rectangle (exact hits still win) so edges remain forgiving without turning
// the whole panel into one giant target.
constexpr float TouchRectSlopX(float left,float right) {
    return std::min(0.012f,std::max(0.006f,(right-left)*0.08f));
}
constexpr float TouchRectSlopY(float top,float bottom) {
    return std::min(0.012f,std::max(0.006f,(bottom-top)*0.08f));
}
constexpr bool TouchRectContainsExpanded(float x,float y,float left,float top,float right,float bottom) {
    if(right<left || bottom<top)return false;
    const float sx=TouchRectSlopX(left,right), sy=TouchRectSlopY(top,bottom);
    return x>=left-sx && x<=right+sx && y>=top-sy && y<=bottom+sy;
}
constexpr float TouchRectDistanceSquared(float x,float y,float left,float top,float right,float bottom) {
    const float dx=x<left?left-x:(x>right?x-right:0.f);
    const float dy=y<top?top-y:(y>bottom?y-bottom:0.f);
    return dx*dx+dy*dy;
}
constexpr float TouchRectCenterDistanceSquared(float x,float y,float left,float top,float right,float bottom) {
    const float dx=x-(left+right)*0.5f, dy=y-(top+bottom)*0.5f;
    return dx*dx+dy*dy;
}
constexpr uint32_t Encode(uint32_t serial,Kind kind,Navigation nav){
    return ((serial&0x07ffffffu)<<4)|(uint32_t(nav)<<2)|uint32_t(kind);
}
constexpr bool Menu(uint32_t token) { return Type(token)==Kind::Partial || Type(token)==Kind::Fullscreen; }
constexpr bool Fresh(uint32_t now,uint32_t then) { return uint32_t(now-then)<=250; }
constexpr bool ValidGesture(uint32_t token,uint32_t owner) { return Menu(token)&&token==owner; }
constexpr bool TouchGameplayInputAllowed(uint32_t token) {
    const Kind kind=Type(token);
    // Partial panels own only their hit regions. Fullscreen and tab/grid
    // surfaces cover the game and therefore keep virtual gameplay buttons off.
    return kind==Kind::Gameplay || (kind==Kind::Partial && !MajorUi(token));
}
constexpr bool SuppressCamera(uint32_t token,uint32_t /*owner*/) {
    // Modal dialogs and large native interfaces own touch focus; don't feed
    // their touches into the gameplay camera.
    return MajorUi(token);
}
struct Rect { float l=0,t=0,r=0,b=0;
    bool Contains(float x,float y) const { return x>=l && x<=r && y>=t && y<=b; }
};
// Use the envelope of native item hitboxes as a conservative approximation of
// the visible menu panel. A guard band protects non-interactive panel chrome;
// uncertain/tiny bounds never authorize an outside-dismiss action.
constexpr bool OutsideSurfaceAt(float x,float y,const Rect& bounds) {
    if(!std::isfinite(x)||!std::isfinite(y)||x<0.f||y<0.f||x>1.f||y>1.f||
       !std::isfinite(bounds.l)||!std::isfinite(bounds.t)||!std::isfinite(bounds.r)||!std::isfinite(bounds.b)||
       bounds.r<bounds.l||bounds.b<bounds.t||
       bounds.r-bounds.l<0.18f||bounds.b-bounds.t<0.12f)return false;
    // Ignore the panel edge and its touch tolerance. Dismiss only in a small
    // neighborhood around the surface; remote screen corners must never act
    // like a global Back button.
    constexpr float guard=0.045f, reach=0.15f;
    const float dx=x<bounds.l?bounds.l-x:(x>bounds.r?x-bounds.r:0.f);
    const float dy=y<bounds.t?bounds.t-y:(y>bounds.b?y-bounds.b:0.f);
    const bool outsideGuard=x<bounds.l-guard||x>bounds.r+guard||
                            y<bounds.t-guard||y>bounds.b+guard;
    // At a side edge the other axis is naturally inside the rectangle, so
    // measure distance from the actual surface but apply the guard per axis.
    return outsideGuard&&dx*dx+dy*dy<=reach*reach;
}
struct Regions {
    std::array<Rect,32> rects{};
    size_t count=0;
    void Add(Rect a) {
        if (!std::isfinite(a.l)||!std::isfinite(a.t)||!std::isfinite(a.r)||!std::isfinite(a.b)) return;
        a.l=std::clamp(a.l,0.f,1.f); a.r=std::clamp(a.r,0.f,1.f);
        a.t=std::clamp(a.t,0.f,1.f); a.b=std::clamp(a.b,0.f,1.f);
        float w=a.r-a.l,h=a.b-a.t;
        // Panel candidates only: ignore tiny glyphs, narrow bars and fullscreen fades.
        if(w<.075f || h<.033f || w*h<.004f || w*h>.82f) return;
        for(size_t i=0;i<count;i++){
            const Rect& q=rects[i];
            if(std::abs(q.l-a.l)+std::abs(q.r-a.r)+std::abs(q.t-a.t)+std::abs(q.b-a.b)<.025f) return;
        }
        if(count<rects.size()) rects[count++]=a;
    }
    bool Hit(float x,float y) const {
        for(size_t i=0;i<count;i++) {
            const Rect& r=rects[i];
            if(TouchRectContainsExpanded(x,y,r.l,r.t,r.r,r.b)) return true;
        }
        return false;
    }
};
inline Regions Difference(const Regions& current,const Regions& baseline) {
    Regions out;
    for(size_t i=0;i<current.count;i++){
        const auto& a=current.rects[i]; bool same=false;
        for(size_t j=0;j<baseline.count;j++){
            const auto& b=baseline.rects[j];
            if(std::abs(a.l-b.l)+std::abs(a.r-b.r)+std::abs(a.t-b.t)+std::abs(a.b-b.b)<.035f){same=true;break;}
        }
        if(!same)out.Add(a);
    }
    return out;
}
}
