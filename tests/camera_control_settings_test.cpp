#include "camera_control_settings.h"
#include "preview.h"
#include <cassert>

namespace {
void test_default_mode() {
    tycapture::VideoControl control{-10, 10, 2, -4, VideoProcAmp_Flags_Manual, 0, VideoProcAmp_Flags_Manual};
    assert(tycapture::default_control_mode(control) == VideoProcAmp_Flags_Manual);
    control.default_value = -3;
    assert(tycapture::default_control_mode(control) == 0);
    control.default_value = -4;
    control.capabilities |= VideoProcAmp_Flags_Auto;
    control.flags = VideoProcAmp_Flags_Auto;
    assert(tycapture::default_control_mode(control) == VideoProcAmp_Flags_Manual);
    control.startup_auto = true;
    control.flags = VideoProcAmp_Flags_Manual;
    assert(tycapture::default_control_mode(control) == VideoProcAmp_Flags_Auto);
    control.startup_auto = false;
    control.capabilities = VideoProcAmp_Flags_Auto;
    assert(tycapture::default_control_mode(control) == VideoProcAmp_Flags_Auto);
    control.capabilities = 0;
    assert(tycapture::default_control_mode(control) == 0);
}
}

int wmain() {
    test_default_mode();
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
    const auto first_valid = SUCCEEDED(first_result);
    const auto* valid_id = first_valid ? L"camera-a" : L"camera-b";
    const auto* invalid_id = first_valid ? L"camera-b" : L"camera-a";
    const auto& original = first_valid ? a[0] : b[0];
    const tycapture::SavedCameraControl reset{tycapture::ControlKind::Camera, CameraControl_Focus, 36, CameraControl_Flags_Manual};
    assert(SUCCEEDED(tycapture::update_camera_control(key, valid_id, reset)));
    assert(SUCCEEDED(tycapture::load_camera_controls(key, valid_id, out)) && out.size() == 2);
    assert(out[0].kind == original.kind && out[0].property == original.property && out[0].value == original.value && out[0].flags == original.flags);
    assert(out[1].kind == reset.kind && out[1].property == reset.property && out[1].value == 36);
    auto auto_reset = reset;
    auto_reset.flags = CameraControl_Flags_Auto;
    auto_reset.value = 20;
    assert(SUCCEEDED(tycapture::update_camera_control(key, valid_id, auto_reset)));
    assert(SUCCEEDED(tycapture::load_camera_controls(key, valid_id, out)) && out.size() == 2);
    assert(out[0].value == original.value && out[1].flags == CameraControl_Flags_Auto && out[1].value == 20);
    assert(FAILED(tycapture::update_camera_control(key, invalid_id, reset)));
    assert(FAILED(tycapture::load_camera_controls(key, invalid_id, out)));
    assert(SUCCEEDED(tycapture::update_camera_control(key, L"camera-c", reset)));
    assert(SUCCEEDED(tycapture::load_camera_controls(key, L"camera-c", out)) && out.size() == 1 && out[0].value == 36);
    RegCloseKey(key);
    assert(RegDeleteKeyW(HKEY_CURRENT_USER, key_name.c_str()) == ERROR_SUCCESS);
}
