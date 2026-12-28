#include "camera_control_settings.h"
#include "agent_protocol.h"
#include "preview.h"
#include <cassert>

namespace {
void test_default_mode() {
    tycapture::VideoControl control{-10, 10, 2, -4, VideoProcAmp_Flags_Manual, 0, VideoProcAmp_Flags_Manual};
    assert(tycapture::default_control_mode(control) == VideoProcAmp_Flags_Manual);
    control.default_value = -3;
    assert(tycapture::default_control_mode(control) == 0);
    control.default_value = -12;
    assert(tycapture::default_control_mode(control) == 0);
    control.capabilities |= VideoProcAmp_Flags_Auto;
    assert(tycapture::default_control_mode(control) == VideoProcAmp_Flags_Auto);
    control.flags = VideoProcAmp_Flags_Auto;
    assert(tycapture::default_control_mode(control) == VideoProcAmp_Flags_Auto);
    control.capabilities = VideoProcAmp_Flags_Auto;
    assert(tycapture::default_control_mode(control) == VideoProcAmp_Flags_Auto);
    control.capabilities = 0;
    assert(tycapture::default_control_mode(control) == 0);
}

void test_tune_persistence(HKEY key, const wchar_t* device_id, bool cancel) {
    using namespace tycapture;
    const SavedCameraControl original{ControlKind::Camera, CameraControl_Exposure, -14, CameraControl_Flags_Auto, true};
    auto live = original;
    CameraControlSaveOverrides overrides;
    assert(overrides.keep(original));
    live.flags = CameraControl_Flags_Manual;
    if (cancel) {
        live = original;
        assert(update_camera_control(key, device_id, live) == S_OK);
        overrides.erase(live.kind, live.property);
    } else {
        // A subsequent trial must keep the first snapshot even if the camera now reports manual mode.
        assert(!overrides.keep(live));
    }
    SavedCameraControls saved = overrides.entries();
    if (!overrides.find(live.kind, live.property)) saved.push_back(live);
    assert(update_camera_controls(key, device_id, saved) == S_OK);
    assert(live.value == -14 && live.flags == (cancel ? CameraControl_Flags_Auto : CameraControl_Flags_Manual));
    SavedCameraControls loaded;
    assert(load_camera_controls(key, device_id, loaded) == S_OK);
    assert(loaded.size() == 1 && loaded.front().value == -14 && loaded.front().flags == CameraControl_Flags_Auto);
    assert(loaded.front().auto_tune);
}

void test_reset_and_replay(HKEY key) {
    using namespace tycapture;
    constexpr auto device_id = L"reset-and-replay";
    VideoControl driver{-14, -5, 1, -14, CameraControl_Flags_Auto | CameraControl_Flags_Manual,
                        -14, CameraControl_Flags_Manual};
    auto set = [&](long value, long mode) {
        driver.flags = mode;
        if (mode == CameraControl_Flags_Manual) driver.value = value;
        return S_OK;
    };
    SavedCameraControl record{ControlKind::Camera, CameraControl_Exposure, driver.value, driver.flags, true};
    assert(update_camera_control(key, device_id, record) == S_OK);
    record.flags = default_control_mode(driver);
    record.value = driver.default_value;
    assert(apply_camera_control_setting(driver, record.value, record.flags, set) == S_OK);
    assert(update_camera_control(key, device_id, record) == S_OK);
    SavedCameraControls loaded;
    assert(load_camera_controls(key, device_id, loaded) == S_OK);
    assert(loaded.size() == 1 && loaded.front().flags == CameraControl_Flags_Auto && loaded.front().value == -14);

    // An automatic reading saved by another driver can be outside the current manual range.
    record.value = -20;
    assert(update_camera_control(key, device_id, record) == S_OK);
    assert(load_camera_controls(key, device_id, loaded) == S_OK);
    const auto& saved = loaded.front();
    driver.flags = CameraControl_Flags_Manual;
    driver.value = -8;
    assert(saved.value == -20 && !valid_manual_control_value(driver, saved.value));
    assert(apply_camera_control_setting(driver, saved.value, saved.flags, set) == S_OK);
    assert(driver.flags == CameraControl_Flags_Auto && driver.value == -8);
    assert(apply_camera_control_setting(driver, saved.value, CameraControl_Flags_Manual, set) == E_INVALIDARG);
    assert(driver.flags == CameraControl_Flags_Auto && driver.value == -8);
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
    assert(!out[0].auto_tune);
    auto tuned = reset;
    tuned.auto_tune = true;
    assert(SUCCEEDED(tycapture::update_camera_controls(key, L"camera-c", {tuned, a[0]})));
    assert(SUCCEEDED(tycapture::load_camera_controls(key, L"camera-c", out)));
    assert(out.size() == 2 && out[0].auto_tune && !out[1].auto_tune);
    assert(SUCCEEDED(tycapture::update_camera_control(key, L"camera-c", auto_reset)));
    assert(SUCCEEDED(tycapture::load_camera_controls(key, L"camera-c", out)));
    assert(out[0].auto_tune && out[0].flags == CameraControl_Flags_Auto);
    test_tune_persistence(key, L"exit-during-adjustment", false);
    test_tune_persistence(key, L"stop-with-adjustment-applied", false);
    test_tune_persistence(key, L"stop-after-cancel", true);
    test_reset_and_replay(key);
    RegCloseKey(key);
    assert(RegDeleteKeyW(HKEY_CURRENT_USER, key_name.c_str()) == ERROR_SUCCESS);
}
