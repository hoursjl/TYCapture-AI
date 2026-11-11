#include "view_settings.h"
#include <cassert>
#include <string>

int main() {
    const std::wstring path = L"Software\\TYcapture-AI-renderer-settings-test-" + std::to_wstring(GetCurrentProcessId());
    HKEY key = nullptr; DWORD disposition = 0;
    assert(RegCreateKeyExW(HKEY_CURRENT_USER, path.c_str(), 0, nullptr, 0, KEY_ALL_ACCESS, nullptr, &key, &disposition) == ERROR_SUCCESS);
    assert(disposition == REG_CREATED_NEW_KEY);
    tycapture::RendererSettings renderer{true, true};
    assert(tycapture::load_renderer_settings(key, renderer) == S_FALSE && renderer.windowless && renderer.crosshair);
    assert(SUCCEEDED(tycapture::save_view_settings(key, {2, true, false, L"display"})));
    assert(SUCCEEDED(tycapture::save_renderer_settings(key, {false, false})));
    assert(SUCCEEDED(tycapture::load_renderer_settings(key, renderer)) && !renderer.windowless && !renderer.crosshair);
    assert(SUCCEEDED(tycapture::save_renderer_settings(key, {true, false})));
    assert(SUCCEEDED(tycapture::load_renderer_settings(key, renderer)) && renderer.windowless && !renderer.crosshair);
    assert(SUCCEEDED(tycapture::save_renderer_settings(key, {true, true})));
    assert(SUCCEEDED(tycapture::load_renderer_settings(key, renderer)) && renderer.windowless && renderer.crosshair);
    assert(tycapture::save_renderer_settings(key, {false, true}) == E_INVALIDARG);
    tycapture::ViewSettings view;
    assert(SUCCEEDED(tycapture::load_view_settings(key, view)) && view.aspect == 2 && view.display == L"display");
    for (const DWORD invalid : {2u, 4u}) {
        assert(RegSetValueExW(key, L"RendererOptions", 0, REG_DWORD, reinterpret_cast<const BYTE*>(&invalid), sizeof(invalid)) == ERROR_SUCCESS);
        assert(tycapture::load_renderer_settings(key, renderer) == HRESULT_FROM_WIN32(ERROR_INVALID_DATA) && renderer.windowless && renderer.crosshair);
    }
    const DWORD value = 1;
    assert(RegSetValueExW(key, L"RendererOptions", 0, REG_BINARY, reinterpret_cast<const BYTE*>(&value), sizeof(value)) == ERROR_SUCCESS);
    assert(tycapture::load_renderer_settings(key, renderer) == HRESULT_FROM_WIN32(ERROR_INVALID_DATA) && renderer.windowless && renderer.crosshair);
    assert(tycapture::load_renderer_settings(nullptr, renderer) == E_INVALIDARG);
    assert(tycapture::save_renderer_settings(nullptr, renderer) == E_INVALIDARG);
    HKEY read_only = nullptr;
    assert(RegOpenKeyExW(HKEY_CURRENT_USER, path.c_str(), 0, KEY_QUERY_VALUE, &read_only) == ERROR_SUCCESS);
    assert(tycapture::save_renderer_settings(read_only, {}) == HRESULT_FROM_WIN32(ERROR_ACCESS_DENIED));
    RegCloseKey(read_only); RegCloseKey(key);
    assert(RegDeleteKeyW(HKEY_CURRENT_USER, path.c_str()) == ERROR_SUCCESS);
}
