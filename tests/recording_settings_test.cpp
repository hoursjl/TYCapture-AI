#include "recording_settings.h"
#include <cassert>
#include <string>

int wmain() {
    const std::wstring name = L"Software\\TYcapture-AI-recording-test-" + std::to_wstring(GetCurrentProcessId());
    HKEY key = nullptr; DWORD disposition = 0;
    assert(RegCreateKeyExW(HKEY_CURRENT_USER, name.c_str(), 0, nullptr, 0, KEY_ALL_ACCESS, nullptr, &key, &disposition) == ERROR_SUCCESS);
    assert(disposition == REG_CREATED_NEW_KEY);
    tycapture::RecordingSettings settings{15, 12};
    assert(tycapture::load_recording_settings(key, settings) == S_FALSE);
    assert(settings.limit_seconds == 15 && settings.hevc_mbps == 12);
    assert(SUCCEEDED(tycapture::save_recording_settings(key, {3600, 24, tycapture::AviMaster::Audio})));
    assert(SUCCEEDED(tycapture::load_recording_settings(key, settings)));
    assert(settings.limit_seconds == 3600 && settings.hevc_mbps == 24);
    assert(settings.avi_master == tycapture::AviMaster::Audio);
    assert(tycapture::save_recording_settings(key, {1, 1, static_cast<tycapture::AviMaster>(9)}) == E_INVALIDARG);
    assert(tycapture::save_recording_settings(key, {86401, 1}) == E_INVALIDARG);
    assert(tycapture::save_recording_settings(key, {1, 101}) == E_INVALIDARG);
    HKEY read_only = nullptr;
    assert(RegOpenKeyExW(HKEY_CURRENT_USER, name.c_str(), 0, KEY_QUERY_VALUE, &read_only) == ERROR_SUCCESS);
    assert(tycapture::save_recording_settings(read_only, {0, 0}) == HRESULT_FROM_WIN32(ERROR_ACCESS_DENIED));
    RegCloseKey(read_only);
    assert(SUCCEEDED(tycapture::load_recording_settings(key, settings)) && settings.limit_seconds == 3600 && settings.hevc_mbps == 24);
    const DWORD bad[] = {1, 10, 101};
    assert(RegSetValueExW(key, L"Recording", 0, REG_BINARY, reinterpret_cast<const BYTE*>(bad), sizeof(bad)) == ERROR_SUCCESS);
    settings = {15, 12};
    assert(FAILED(tycapture::load_recording_settings(key, settings)) && settings.limit_seconds == 15 && settings.hevc_mbps == 12);
    const DWORD legacy[] = {1, 10, 11};
    assert(RegSetValueExW(key, L"Recording", 0, REG_BINARY, reinterpret_cast<const BYTE*>(legacy), sizeof(legacy)) == ERROR_SUCCESS);
    assert(SUCCEEDED(tycapture::load_recording_settings(key, settings)) && settings.limit_seconds == 10 && settings.hevc_mbps == 11 && settings.avi_master == tycapture::AviMaster::None);
    const DWORD invalid_master[] = {2, 10, 11, 9};
    assert(RegSetValueExW(key, L"Recording", 0, REG_BINARY, reinterpret_cast<const BYTE*>(invalid_master), sizeof(invalid_master)) == ERROR_SUCCESS);
    assert(FAILED(tycapture::load_recording_settings(key, settings)) && settings.limit_seconds == 10 && settings.avi_master == tycapture::AviMaster::None);
    const DWORD version[] = {3, 10, 10};
    assert(RegSetValueExW(key, L"Recording", 0, REG_BINARY, reinterpret_cast<const BYTE*>(version), sizeof(version)) == ERROR_SUCCESS);
    assert(FAILED(tycapture::load_recording_settings(key, settings)) && settings.limit_seconds == 10 && settings.hevc_mbps == 11);
    assert(RegSetValueExW(key, L"Recording", 0, REG_DWORD, reinterpret_cast<const BYTE*>(bad), sizeof(DWORD)) == ERROR_SUCCESS);
    assert(FAILED(tycapture::load_recording_settings(key, settings)) && settings.limit_seconds == 10 && settings.hevc_mbps == 11);
    RegCloseKey(key);
    assert(RegDeleteKeyW(HKEY_CURRENT_USER, name.c_str()) == ERROR_SUCCESS);
}
