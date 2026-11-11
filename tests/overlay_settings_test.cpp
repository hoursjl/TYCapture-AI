#include "view_settings.h"
#include <cassert>
#include <string>

int main() {
    const std::wstring path = L"Software\\TYcapture-AI-overlay-settings-test-" + std::to_wstring(GetCurrentProcessId());
    HKEY key = nullptr; DWORD disposition = 0;
    assert(RegCreateKeyExW(HKEY_CURRENT_USER, path.c_str(), 0, nullptr, 0, KEY_ALL_ACCESS, nullptr, &key, &disposition) == ERROR_SUCCESS);
    assert(disposition == REG_CREATED_NEW_KEY);
    tycapture::OverlaySettings settings{L"unchanged", 42};
    assert(tycapture::load_overlay_settings(key, settings) == S_FALSE && settings.path == L"unchanged" && settings.opacity == 42);
    assert(SUCCEEDED(tycapture::save_overlay_settings(key, {L"C:\\images\\overlay.png", 192})));
    assert(SUCCEEDED(tycapture::load_overlay_settings(key, settings)) && settings.path == L"C:\\images\\overlay.png" && settings.opacity == 192);
    assert(SUCCEEDED(tycapture::save_overlay_settings(key, {L"", 0})));
    assert(SUCCEEDED(tycapture::load_overlay_settings(key, settings)) && settings.path.empty() && settings.opacity == 0);
    assert(tycapture::save_overlay_settings(key, {std::wstring(32768, L'a'), 1}) == E_INVALIDARG);
    assert(tycapture::save_overlay_settings(key, {std::wstring(L"x\0y", 3), 1}) == E_INVALIDARG);
    const DWORD invalid[] = {1, 256, 0};
    assert(RegSetValueExW(key, L"Overlay", 0, REG_BINARY, reinterpret_cast<const BYTE*>(invalid), sizeof(invalid)) == ERROR_SUCCESS);
    assert(tycapture::load_overlay_settings(key, settings) == HRESULT_FROM_WIN32(ERROR_INVALID_DATA) && settings.path.empty() && settings.opacity == 0);
    assert(tycapture::load_overlay_settings(nullptr, settings) == E_INVALIDARG);
    RegCloseKey(key);
    assert(RegDeleteKeyW(HKEY_CURRENT_USER, path.c_str()) == ERROR_SUCCESS);
}
