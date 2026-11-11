#pragma once
#include <windows.h>

namespace tycapture {
struct StillSettings { bool during_recording = false; bool timed = false; };
HRESULT save_still_settings(HKEY key, const StillSettings& settings);
HRESULT load_still_settings(HKEY key, StillSettings& settings);
HRESULT save_external_still_setting(HKEY key, bool enabled);
HRESULT load_external_still_setting(HKEY key, bool& enabled);
}
