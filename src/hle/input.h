#pragma once
// Controller state shared between the platform layer (Android input events) and nn::hid.
#include <atomic>
#include <cstdint>

namespace dsr::input {

// nn::hid::NpadButton bit positions.
enum Button : uint64_t {
    kA = 1ull << 0, kB = 1ull << 1, kX = 1ull << 2, kY = 1ull << 3,
    kStickL = 1ull << 4, kStickR = 1ull << 5, kL = 1ull << 6, kR = 1ull << 7,
    kZL = 1ull << 8, kZR = 1ull << 9, kPlus = 1ull << 10, kMinus = 1ull << 11,
    kLeft = 1ull << 12, kUp = 1ull << 13, kRight = 1ull << 14, kDown = 1ull << 15,
};

struct PadState {
    uint64_t buttons = 0;
    int32_t lx = 0, ly = 0, rx = 0, ry = 0;  // -32767..32767, +y = up
};

// Platform side: update with the latest state (thread-safe).
void SetPad(const PadState& s);
// Touch controls (merged with the controller): buttons held and the on-screen sticks (-1..1, +y = up).
void SetTouch(uint64_t buttons, float lx, float ly, float rx, float ry,
              uint64_t menuButtons=0, uint32_t menuToken=0);
void SetTouchLegacyMode(bool enabled);
// touch_camera_mode = swipe; true while it is (the touch right stick is non-zero in that mode).
void SetTouchSwipe(bool on);
bool TouchSwipeActive();
#if defined(DSR_X64_GUEST_BACKEND)
// Desktop raw mouse is a distinct input source. The verified camera hook
// drains its relative counts once per game update, not per host HID poll.
void SetDesktopMouseHookReady(bool ready);
bool DesktopMouseHookReady();
void SetDesktopMouseActive(bool active);
void AddDesktopMouseCounts(float dx,float dy);
bool ConsumeDesktopMouse(float& dx,float& dy);
#endif
// HLE side: snapshot plus a monotonically increasing sampling number.
PadState GetPad(int64_t* sampling_number);

}  // namespace dsr::input
