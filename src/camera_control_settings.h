#pragma once
#include "agent_protocol.h"
#include <windows.h>
#include <string>
#include <vector>

namespace tycapture {
struct SavedCameraControl {
    ControlKind kind;
    long property;
    long value;
    long flags;
};
using SavedCameraControls = std::vector<SavedCameraControl>;
HRESULT save_camera_controls(HKEY key, const std::wstring& device_id, const SavedCameraControls& controls);
HRESULT load_camera_controls(HKEY key, const std::wstring& device_id, SavedCameraControls& controls);
}
