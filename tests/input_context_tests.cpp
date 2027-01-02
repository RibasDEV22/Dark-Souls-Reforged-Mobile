#include "runtime/input_context_policy.h"
#include <cassert>
using namespace dsr::input_context;
int main(){
    dsr::menu_swipe::State s{};
    assert(Classify(s,true,false)==Kind::Gameplay);
    assert(Classify(s,false,false)==Kind::Unknown);
    assert(Classify(s,true,false,true)==Kind::Gameplay); // known override wins over stale native menu evidence
    assert(Classify(s,false,false,true)==Kind::Fullscreen); // native menu is fallback only when override is unknown
    s.words[0x11]=1;
    assert(Classify(s,true,false,true)==Kind::Partial);
    assert(Profile(s,false)==Navigation::Dialog);
    s={};s.words[8]=8;
    assert(Classify(s,false,false,true)==Kind::Partial);
    s={};
    assert(!Menu(Encode(1,Kind::Gameplay,Navigation::Adaptive)));
    assert(!Menu(Encode(1,Kind::Unknown,Navigation::Adaptive)));
    assert(Menu(Encode(1,Kind::Partial,Navigation::Adaptive)));
    assert(Menu(Encode(1,Kind::Fullscreen,Navigation::Adaptive)));
    s.words[8]=8;assert(Classify(s,false,false)==Kind::Partial);
    s.words[8]=3;assert(Classify(s,true,false)==Kind::Gameplay);
    s.words[9]=2;assert(Classify(s,true,false)==Kind::Partial);
    s={};s.words[0x34]=1;assert(Classify(s,true,false)==Kind::Partial);
    s={};assert(Classify(s,true,true)==Kind::Partial);
    s.words[2]=1;assert(Classify(s,false,false)==Kind::Fullscreen);
    s={};s.overrideValue=1;assert(Classify(s,true,false)==Kind::Fullscreen);
    uint32_t a=Encode(10,Kind::Partial,Navigation::Adaptive);
    uint32_t b=Encode(11,Kind::Partial,Navigation::Adaptive);
    uint32_t g=Encode(12,Kind::Gameplay,Navigation::Adaptive);
    uint32_t f=Encode(13,Kind::Fullscreen,Navigation::Adaptive);
    assert(ValidGesture(a,a)&&!ValidGesture(b,a)&&!ValidGesture(g,a));
    assert(!SuppressCamera(a,a)&&!SuppressCamera(b,a)&&!SuppressCamera(g,0)&&SuppressCamera(f,0));
    const auto tabs=Encode(14,Kind::Partial,Navigation::Tabs);
    const auto grid=Encode(15,Kind::Partial,Navigation::Grid);
    const auto dialog=Encode(16,Kind::Partial,Navigation::Dialog);
    assert(SuppressCamera(tabs,0)&&SuppressCamera(grid,0));
    assert(SuppressCamera(dialog,0)&&SuppressCamera(dialog,dialog));
    assert(OutsideDismissible(Encode(17,Kind::Fullscreen,Navigation::Adaptive)));
    assert(OutsideDismissible(tabs)&&OutsideDismissible(grid));
    assert(!OutsideDismissible(dialog));
    assert(!OutsideDismissible(Encode(18,Kind::Fullscreen,Navigation::Dialog)));
    assert(Fresh(4,0xfffffffeu)&&!Fresh(251,0));
    s={};s.words[8]=8;assert(Profile(s,false)==Navigation::Tabs);
    s.words[3]=1;assert(Profile(s,false)==Navigation::Grid);
    s.words[9]=2;assert(Profile(s,false)==Navigation::Dialog);
    s={};assert(Profile(s,true)==Navigation::Dialog);
    auto encoded=Encode(23,Kind::Partial,Navigation::Dialog);
    assert(Type(encoded)==Kind::Partial&&NavigationOf(encoded)==Navigation::Dialog);
    assert(!ValidGesture(encoded,Encode(23,Kind::Partial,Navigation::Tabs)));
    assert(MajorUi(Encode(24,Kind::Partial,Navigation::Dialog)));
    assert(MajorUi(Encode(24,Kind::Partial,Navigation::Tabs)));
    assert(MajorUi(Encode(24,Kind::Partial,Navigation::Grid)));
    assert(MajorUi(Encode(24,Kind::Fullscreen,Navigation::Adaptive)));
    assert(DialogTouchZone(.5f,.8f));
    assert(DialogTouchZone(.02f,.70f));
    assert(DialogTouchZone(.5f,.67f));
    assert(DialogTouchZone(.5f,.35f));
    assert(!DialogTouchZone(.5f,.25f));
    assert(!DialogTouchZone(.99f,.8f));
    assert(TouchRectContains(.5f,.5f,.1f,.1f,.9f,.9f));
    assert(TouchRectContains(.1f,.1f,.1f,.1f,.9f,.9f));
    assert(TouchRectContains(.9f,.9f,.1f,.1f,.9f,.9f));
    assert(!TouchRectContains(.95f,.5f,.1f,.1f,.9f,.9f));
    assert(!TouchRectContains(.5f,.05f,.1f,.1f,.9f,.9f));
    assert(TouchRectContainsExpanded(.095f,.5f,.1f,.1f,.9f,.9f));
    assert(TouchRectContainsExpanded(.5f,.885f,.1f,.1f,.9f,.9f));
    assert(TouchRectContainsExpanded(.093f,.15f,.1f,.1f,.2f,.2f)); // small, bounded target tolerance
    assert(!TouchRectContainsExpanded(.05f,.5f,.1f,.1f,.9f,.9f));
    assert(TouchRectDistanceSquared(.95f,.5f,.1f,.1f,.9f,.9f)>0.f);
    assert(TouchRectDistanceSquared(.5f,.5f,.1f,.1f,.9f,.9f)==0.f);
    const Rect panel{.18f,.14f,.82f,.86f};
    assert(!OutsideSurfaceAt(.50f,.50f,panel));
    assert(!OutsideSurfaceAt(.14f,.50f,panel)); // inside the 4.5% guard band
    assert(OutsideSurfaceAt(.05f,.50f,panel)); // near the left edge
    assert(OutsideSurfaceAt(.50f,.05f,panel)); // near the top edge
    assert(!OutsideSurfaceAt(.00f,.50f,panel)); // too far from the UI
    assert(!OutsideSurfaceAt(-.01f,.50f,panel)); // invalid coordinates fail closed
    assert(!OutsideSurfaceAt(.50f,.50f,Rect{})); // insufficient bounds fail closed
    assert(TouchGameplayInputAllowed(Encode(30,Kind::Gameplay,Navigation::Adaptive)));
    assert(!TouchGameplayInputAllowed(Encode(31,Kind::Unknown,Navigation::Adaptive)));
    assert(!TouchGameplayInputAllowed(dialog));
    assert(!TouchGameplayInputAllowed(tabs));
    assert(!TouchGameplayInputAllowed(grid));
    assert(!TouchGameplayInputAllowed(Encode(32,Kind::Fullscreen,Navigation::Adaptive)));
    Regions hud,menu;
    hud.Add({.01f,.01f,.30f,.07f});
    menu.Add({.01f,.01f,.30f,.07f});menu.Add({.5f,.2f,.9f,.7f});
    menu.Add({0,0,1,1});menu.Add({.1f,.1f,.11f,.11f});
    auto filtered=Difference(menu,hud);
    assert(filtered.count==1&&filtered.Hit(.7f,.4f)&&!filtered.Hit(.1f,.04f));
    assert(!filtered.Hit(.95f,.4f));
}
