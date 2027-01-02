#pragma once
#include <array>
#include <cstdint>
namespace dsr::menu_swipe {
// Switch 1.0.0 main+0x5814bc, identified by its IsFullscreenMenu debug label.
// main+0x5811e0 and +0x580b78 are the native menu table setter/getter.
// StartTab uses entry 8; only 8 is its stable open state (closing/transition
// states are deliberately not accepted). No observation of +/B inputs.
struct State {
    std::array<uint32_t,0x166> words{};
    uint8_t extra=0;
    uint8_t overrideValue=0xff;
};
constexpr bool Fullscreen(const State& s) {
    const auto& w=s.words;
    if (s.overrideValue==1) return true;
    const bool native=w[2]||w[3]||w[0x15]||w[0x13]||w[0x165]||w[0x3b]||
        w[0x42]||w[0x19]||w[0x41]||w[0x1a]||(w[0xb0]&&(s.extra&1));
    return native && (s.overrideValue&1);
}
constexpr bool Active(const State& s) {
    return Fullscreen(s) || s.words[8]==8;
}
}
