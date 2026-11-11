#pragma once
#include <windows.h>
#include <string>

namespace tycapture {
struct DeviceSettings {
    std::wstring video_id;
    std::wstring audio_id;
};
HRESULT save_device_settings(HKEY key, const DeviceSettings& settings);
HRESULT load_device_settings(HKEY key, DeviceSettings& settings);
}
