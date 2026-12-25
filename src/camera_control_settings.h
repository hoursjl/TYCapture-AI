#pragma once
#include "agent_protocol.h"
#include <windows.h>
#include <string>
#include <vector>

namespace tycapture {
struct VideoControl;

bool valid_manual_control_value(const VideoControl& control, long value);
long default_control_mode(const VideoControl& control);

struct SavedCameraControl {
    ControlKind kind;
    long property;
    long value;
    long flags;
};
using SavedCameraControls = std::vector<SavedCameraControl>;
HRESULT save_camera_controls(HKEY key, const std::wstring& device_id, const SavedCameraControls& controls);
HRESULT update_camera_control(HKEY key, const std::wstring& device_id, const SavedCameraControl& control);
HRESULT load_camera_controls(HKEY key, const std::wstring& device_id, SavedCameraControls& controls);
}
