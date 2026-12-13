#include "../src/runtime/menu_swipe_state.h"
#include <cassert>
int main() {
    using namespace dsr::menu_swipe;
    State s;
    assert(!Active(s)); s.words[8]=7; assert(!Active(s));
    s.words[8]=8; assert(Active(s)); s.words[8]=3; assert(!Active(s));
    s.words[8]=0; s.words[2]=1; assert(Active(s));
    s.overrideValue=0; assert(!Active(s)); s.overrideValue=1; assert(Active(s));
    s=State{}; s.words[0xb0]=1; assert(!Active(s)); s.extra=1; assert(Active(s));
}
