#pragma once
#include <windows.h>
#include <string>
#include <vector>

namespace tycapture {
enum class ControlKind;
struct VideoControl;

bool valid_manual_control_value(const VideoControl& control, long value);
long default_control_mode(const VideoControl& control);
bool valid_camera_control_setting(const VideoControl& control, long value, long flags);

template<class Write>
HRESULT apply_camera_control_setting(const VideoControl& control, long value, long flags, Write write) {
    if (!valid_camera_control_setting(control, value, flags)) return E_INVALIDARG;
    return write(value, flags);
}

struct SavedCameraControl {
    ControlKind kind;
    long property;
    long value;
    long flags;
    bool auto_tune = false;
};
using SavedCameraControls = std::vector<SavedCameraControl>;

class CameraControlSaveOverrides {
public:
    bool keep(const SavedCameraControl& original);
    const SavedCameraControl* find(ControlKind kind, long property) const;
    void erase(ControlKind kind, long property);
    const SavedCameraControls& entries() const { return entries_; }
    void clear() { entries_.clear(); }
private:
    SavedCameraControls entries_;
};

HRESULT save_camera_controls(HKEY key, const std::wstring& device_id, const SavedCameraControls& controls);
HRESULT update_camera_controls(HKEY key, const std::wstring& device_id, const SavedCameraControls& updates);
HRESULT update_camera_control(HKEY key, const std::wstring& device_id, const SavedCameraControl& control);
HRESULT load_camera_controls(HKEY key, const std::wstring& device_id, SavedCameraControls& controls);
}
