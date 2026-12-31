#pragma once
#include "runtime/input_context_policy.h"
namespace dsr { struct Runtime; }
namespace dsr::input_context {
void Configure(const Runtime& rt);
void Observe(); // only from guest HID polling
void SetDeveloperAccess(bool allowed);
uint32_t Current();
// Launcher overlays are independent of the guest's input/menu classifier.
void SetOverlayMenu(bool open);
bool OverlayMenu();
uint32_t Route(float normalizedX,float normalizedY);
// Reuse the game's Switch 1.0.0 menu hitbox table and selected-item channel.
bool SelectTouchTarget(float normalizedX,float normalizedY,uint32_t expectedToken);
// True only when verified native menu hitboxes describe a reliable panel and
// the point lies clearly outside that panel.
bool OutsideNativeSurface(float normalizedX,float normalizedY,uint32_t expectedToken);
void PublishRegions(uint32_t token,const Regions& regions);
}
