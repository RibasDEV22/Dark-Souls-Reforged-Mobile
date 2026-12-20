#pragma once
#include <windows.h>
namespace dsr::desktop {
// Native, read-only v1 master directory. No admission, gameplay, or voice
// capability is advertised until authenticated Nexus transport is available.
void ShowLobbyDirectory(HWND owner);
}
