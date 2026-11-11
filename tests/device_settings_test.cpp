#include "device_settings.h"
#include <cassert>
#include <string>

int wmain() {
    const std::wstring name = L"Software\\TYcapture-AI-device-test-" + std::to_wstring(GetCurrentProcessId());
    HKEY key = nullptr; DWORD disposition = 0;
    assert(RegCreateKeyExW(HKEY_CURRENT_USER, name.c_str(), 0, nullptr, 0, KEY_ALL_ACCESS, nullptr, &key, &disposition) == ERROR_SUCCESS);
    assert(disposition == REG_CREATED_NEW_KEY);
    tycapture::DeviceSettings settings{L"original-video", L"original-audio"};
    assert(tycapture::load_device_settings(key, settings) == S_FALSE);
    assert(settings.video_id == L"original-video" && settings.audio_id == L"original-audio");
    assert(SUCCEEDED(tycapture::save_device_settings(key, {L"device-video", L"device-audio"})));
    assert(SUCCEEDED(tycapture::load_device_settings(key, settings)));
    assert(settings.video_id == L"device-video" && settings.audio_id == L"device-audio");
    assert(SUCCEEDED(tycapture::save_device_settings(key, {L"device-video", L""})));
    assert(SUCCEEDED(tycapture::load_device_settings(key, settings)) && settings.audio_id.empty());
    assert(tycapture::save_device_settings(key, {std::wstring(4097, L'a'), L""}) == E_INVALIDARG);
    assert(tycapture::save_device_settings(key, {std::wstring(L"bad\0id", 6), L""}) == E_INVALIDARG);
    HKEY read_only = nullptr;
    assert(RegOpenKeyExW(HKEY_CURRENT_USER, name.c_str(), 0, KEY_QUERY_VALUE, &read_only) == ERROR_SUCCESS);
    assert(tycapture::save_device_settings(read_only, {L"other", L""}) == HRESULT_FROM_WIN32(ERROR_ACCESS_DENIED));
    RegCloseKey(read_only);
    const DWORD bad[] = {1, 4000, 4000};
    assert(RegSetValueExW(key, L"Devices", 0, REG_BINARY, reinterpret_cast<const BYTE*>(bad), sizeof(bad)) == ERROR_SUCCESS);
    settings = {L"original-video", L"original-audio"};
    assert(FAILED(tycapture::load_device_settings(key, settings)) && settings.video_id == L"original-video" && settings.audio_id == L"original-audio");
    const struct { DWORD fields[3]; wchar_t text[3]; } embedded{{1, 3, 0}, {L'a', L'\0', L'b'}};
    assert(RegSetValueExW(key, L"Devices", 0, REG_BINARY, reinterpret_cast<const BYTE*>(&embedded), sizeof(embedded.fields) + sizeof(embedded.text)) == ERROR_SUCCESS);
    assert(FAILED(tycapture::load_device_settings(key, settings)) && settings.video_id == L"original-video" && settings.audio_id == L"original-audio");
    const DWORD wrong = 1;
    assert(RegSetValueExW(key, L"Devices", 0, REG_DWORD, reinterpret_cast<const BYTE*>(&wrong), sizeof(wrong)) == ERROR_SUCCESS);
    assert(FAILED(tycapture::load_device_settings(key, settings)) && settings.video_id == L"original-video");
    RegCloseKey(key);
    assert(RegDeleteKeyW(HKEY_CURRENT_USER, name.c_str()) == ERROR_SUCCESS);
}
