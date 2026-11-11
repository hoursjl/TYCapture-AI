#include "camera_control_settings.h"
#include <cassert>

int wmain() {
    const std::wstring key_name = L"Software\\TYcapture-AI-controls-test-" + std::to_wstring(GetCurrentProcessId());
    HKEY key = nullptr; DWORD disposition = 0;
    assert(RegCreateKeyExW(HKEY_CURRENT_USER, key_name.c_str(), 0, nullptr, 0, KEY_ALL_ACCESS, nullptr, &key, &disposition) == ERROR_SUCCESS);
    assert(disposition == REG_CREATED_NEW_KEY);
    tycapture::SavedCameraControls out;
    assert(tycapture::load_camera_controls(key, L"camera-a", out) == S_FALSE);
    const tycapture::SavedCameraControls a{{tycapture::ControlKind::VideoProcAmp, VideoProcAmp_Brightness, 120, VideoProcAmp_Flags_Manual}};
    const tycapture::SavedCameraControls b{{tycapture::ControlKind::Camera, CameraControl_Exposure, -7, CameraControl_Flags_Auto}};
    assert(SUCCEEDED(tycapture::save_camera_controls(key, L"camera-a", a)));
    assert(SUCCEEDED(tycapture::save_camera_controls(key, L"camera-b", b)));
    assert(SUCCEEDED(tycapture::load_camera_controls(key, L"camera-a", out)));
    assert(out.size() == 1 && out[0].value == 120 && out[0].property == VideoProcAmp_Brightness);
    assert(SUCCEEDED(tycapture::load_camera_controls(key, L"camera-b", out)));
    assert(out.size() == 1 && out[0].value == -7 && out[0].kind == tycapture::ControlKind::Camera);
    assert(FAILED(tycapture::save_camera_controls(key, L"", a)));
    auto duplicate = a; duplicate.push_back(a[0]);
    assert(FAILED(tycapture::save_camera_controls(key, L"camera-a", duplicate)));
    auto invalid = a; invalid[0].flags = 3;
    assert(FAILED(tycapture::save_camera_controls(key, L"camera-a", invalid)));
    assert(SUCCEEDED(tycapture::load_camera_controls(key, L"camera-a", out)) && out[0].value == 120);
    wchar_t value_name[128]{}; DWORD name_length = 128;
    assert(RegEnumValueW(key, 0, value_name, &name_length, nullptr, nullptr, nullptr, nullptr) == ERROR_SUCCESS);
    const DWORD malformed = 0;
    assert(RegSetValueExW(key, value_name, 0, REG_BINARY, reinterpret_cast<const BYTE*>(&malformed), sizeof(malformed)) == ERROR_SUCCESS);
    tycapture::SavedCameraControls first = a, second = b;
    const HRESULT first_result = tycapture::load_camera_controls(key, L"camera-a", first);
    const HRESULT second_result = tycapture::load_camera_controls(key, L"camera-b", second);
    assert(FAILED(first_result) != FAILED(second_result));
    assert(first.size() == 1 && first[0].value == 120 && second.size() == 1 && second[0].value == -7);
    RegCloseKey(key);
    assert(RegDeleteKeyW(HKEY_CURRENT_USER, key_name.c_str()) == ERROR_SUCCESS);
}
