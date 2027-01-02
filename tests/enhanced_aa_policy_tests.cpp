#include "hle/nvn/enhanced_super_resolution/aa_policy.h"

#include <cassert>
#include <cstdio>

using dsr::hle::nvn::anti_aliasing::AdaptiveMode;
using dsr::hle::nvn::anti_aliasing::SelectMode;

static_assert(SelectMode(0, 600, 1280, 1080, 2400, false) == 0);
static_assert(SelectMode(5, 600, 1280, 1080, 2400, false) == 5);
static_assert(AdaptiveMode(1280, 720, 1280, 720, false) == 3);
static_assert(AdaptiveMode(900, 1600, 1080, 1920, false) == 6);
static_assert(AdaptiveMode(800, 1600, 1080, 2160, false) == 8);
static_assert(AdaptiveMode(600, 1280, 1080, 2400, false) == 9);
static_assert(AdaptiveMode(600, 1280, 1080, 2400, true) == 8);
static_assert(AdaptiveMode(1280, 720, 1280, 720, true) == 2);

int main() {
    assert(SelectMode(10, 600, 1280, 1080, 2400, false) == 9);
    assert(SelectMode(10, 600, 1280, 1080, 2400, true) == 8);
    std::puts("Enhanced AA resolution policy: PASS");
    return 0;
}
