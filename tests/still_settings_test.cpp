#include "still_settings.h"
#include <cassert>
#include <string>

int wmain() {
    const std::wstring name = L"Software\\TYcapture-AI-still-settings-test-" + std::to_wstring(GetCurrentProcessId());
    HKEY key = nullptr; DWORD disposition = 0;
    assert(RegCreateKeyExW(HKEY_CURRENT_USER, name.c_str(), 0, nullptr, 0, KEY_ALL_ACCESS, nullptr, &key, &disposition) == ERROR_SUCCESS);
    assert(disposition == REG_CREATED_NEW_KEY);
    tycapture::StillSettings settings{true, true};
    assert(tycapture::load_still_settings(key, settings) == S_FALSE && settings.during_recording && settings.timed);
    assert(SUCCEEDED(tycapture::save_still_settings(key, {true, false})));
    assert(SUCCEEDED(tycapture::load_still_settings(key, settings)) && settings.during_recording && !settings.timed);
    assert(SUCCEEDED(tycapture::save_still_settings(key, {false, true})));
    assert(SUCCEEDED(tycapture::load_still_settings(key, settings)) && !settings.during_recording && settings.timed);
    bool external = false;
    assert(tycapture::load_external_still_setting(key, external) == S_FALSE && !external);
    assert(SUCCEEDED(tycapture::save_external_still_setting(key, true)));
    assert(SUCCEEDED(tycapture::load_external_still_setting(key, external)) && external);
    assert(SUCCEEDED(tycapture::save_external_still_setting(key, false)));
    assert(SUCCEEDED(tycapture::load_external_still_setting(key, external)) && !external);
    const DWORD invalid_external = 2;
    assert(RegSetValueExW(key, L"ExternalStillDuringRecording", 0, REG_DWORD, reinterpret_cast<const BYTE*>(&invalid_external), sizeof(invalid_external)) == ERROR_SUCCESS);
    assert(FAILED(tycapture::load_external_still_setting(key, external)) && !external);
    assert(RegSetValueExW(key, L"ExternalStillDuringRecording", 0, REG_BINARY, reinterpret_cast<const BYTE*>(&invalid_external), sizeof(invalid_external)) == ERROR_SUCCESS);
    assert(FAILED(tycapture::load_external_still_setting(key, external)) && !external);
    assert(tycapture::load_external_still_setting(nullptr, external) == E_INVALIDARG);
    assert(tycapture::save_external_still_setting(nullptr, external) == E_INVALIDARG);
    const DWORD invalid = 4;
    assert(RegSetValueExW(key, L"StillOptions", 0, REG_DWORD, reinterpret_cast<const BYTE*>(&invalid), sizeof(invalid)) == ERROR_SUCCESS);
    assert(FAILED(tycapture::load_still_settings(key, settings)) && !settings.during_recording && settings.timed);
    assert(RegSetValueExW(key, L"StillOptions", 0, REG_BINARY, reinterpret_cast<const BYTE*>(&invalid), sizeof(invalid)) == ERROR_SUCCESS);
    assert(FAILED(tycapture::load_still_settings(key, settings)) && !settings.during_recording && settings.timed);
    assert(tycapture::load_still_settings(nullptr, settings) == E_INVALIDARG);
    assert(tycapture::save_still_settings(nullptr, settings) == E_INVALIDARG);
    HKEY read_only = nullptr;
    assert(RegOpenKeyExW(HKEY_CURRENT_USER, name.c_str(), 0, KEY_QUERY_VALUE, &read_only) == ERROR_SUCCESS);
    assert(tycapture::save_still_settings(read_only, {}) == HRESULT_FROM_WIN32(ERROR_ACCESS_DENIED));
    assert(tycapture::save_external_still_setting(read_only, true) == HRESULT_FROM_WIN32(ERROR_ACCESS_DENIED));
    RegCloseKey(read_only); RegCloseKey(key);
    assert(RegDeleteKeyW(HKEY_CURRENT_USER, name.c_str()) == ERROR_SUCCESS);
}
