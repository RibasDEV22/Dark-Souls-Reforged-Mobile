#include "runtime/input_context_policy.h"
#include <cassert>
using namespace dsr::input_context;
int main(){
    dsr::menu_swipe::State s{};
    assert(Classify(s,true,false)==Kind::Gameplay);
    assert(Classify(s,false,false)==Kind::Unknown);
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
    uint32_t a=(10<<2)|2,b=(11<<2)|2,g=(12<<2)|1,f=(13<<2)|3;
    assert(ValidGesture(a,a)&&!ValidGesture(b,a)&&!ValidGesture(g,a));
    assert(SuppressCamera(a,a)&&!SuppressCamera(b,a)&&!SuppressCamera(g,0)&&SuppressCamera(f,0));
    const auto tabs=Encode(14,Kind::Partial,Navigation::Tabs);
    const auto grid=Encode(15,Kind::Partial,Navigation::Grid);
    const auto dialog=Encode(16,Kind::Partial,Navigation::Dialog);
    assert(SuppressCamera(tabs,0)&&SuppressCamera(grid,0));
    assert(!SuppressCamera(dialog,0)&&SuppressCamera(dialog,dialog));
    assert(Fresh(4,0xfffffffeu)&&!Fresh(251,0));
    s={};s.words[8]=8;assert(Profile(s,false)==Navigation::Tabs);
    s.words[3]=1;assert(Profile(s,false)==Navigation::Grid);
    s.words[9]=2;assert(Profile(s,false)==Navigation::Dialog);
    auto encoded=Encode(23,Kind::Partial,Navigation::Dialog);
    assert(Type(encoded)==Kind::Partial&&NavigationOf(encoded)==Navigation::Dialog);
    assert(!ValidGesture(encoded,Encode(23,Kind::Partial,Navigation::Tabs)));
    assert(!MajorUi(Encode(24,Kind::Partial,Navigation::Dialog)));
    assert(MajorUi(Encode(24,Kind::Partial,Navigation::Tabs)));
    assert(MajorUi(Encode(24,Kind::Partial,Navigation::Grid)));
    assert(MajorUi(Encode(24,Kind::Fullscreen,Navigation::Adaptive)));
    assert(DialogTouchZone(.5f,.8f));
    assert(DialogTouchZone(.02f,.70f));
    assert(!DialogTouchZone(.5f,.55f));
    assert(!DialogTouchZone(.99f,.8f));
    Regions hud,menu;
    hud.Add({.01f,.01f,.30f,.07f});
    menu.Add({.01f,.01f,.30f,.07f});menu.Add({.5f,.2f,.9f,.7f});
    menu.Add({0,0,1,1});menu.Add({.1f,.1f,.11f,.11f});
    auto filtered=Difference(menu,hud);
    assert(filtered.count==1&&filtered.Hit(.7f,.4f)&&!filtered.Hit(.1f,.04f));
    assert(!filtered.Hit(.95f,.4f));
}
