#include "snapshot_settings.h"
#include <cassert>
#include <string>

int wmain() {
    const std::wstring name = L"Software\\TYcapture-AI-test-" + std::to_wstring(GetCurrentProcessId());
    HKEY key = nullptr;
    DWORD disposition = 0;
    assert(RegCreateKeyExW(HKEY_CURRENT_USER, name.c_str(), 0, nullptr, 0, KEY_ALL_ACCESS, nullptr, &key, &disposition) == ERROR_SUCCESS);
    assert(disposition == REG_CREATED_NEW_KEY);
    std::wstring path = L"unchanged";
    tycapture::ImageFormat format = tycapture::ImageFormat::Bmp;
    assert(tycapture::load_snapshot_settings(key, path, format) == S_FALSE);
    assert(path == L"unchanged" && format == tycapture::ImageFormat::Bmp);
    const std::wstring expected = L"C:\\Temp\\snapshot.png";
    assert(SUCCEEDED(tycapture::save_snapshot_settings(key, expected, tycapture::ImageFormat::Png)));
    assert(SUCCEEDED(tycapture::load_snapshot_settings(key, path, format)));
    assert(path == expected && format == tycapture::ImageFormat::Png);
    assert(FAILED(tycapture::save_snapshot_settings(key, L"", tycapture::ImageFormat::Png)));
    HKEY read_only = nullptr;
    assert(RegOpenKeyExW(HKEY_CURRENT_USER, name.c_str(), 0, KEY_QUERY_VALUE, &read_only) == ERROR_SUCCESS);
    assert(tycapture::save_snapshot_settings(read_only, expected, tycapture::ImageFormat::Jpeg) == HRESULT_FROM_WIN32(ERROR_ACCESS_DENIED));
    RegCloseKey(read_only);
    assert(SUCCEEDED(tycapture::load_snapshot_settings(key, path, format)) && path == expected && format == tycapture::ImageFormat::Png);
    const BYTE invalid[] = {1, 2, 3};
    assert(RegSetValueExW(key, L"Snapshot", 0, REG_BINARY, invalid, sizeof(invalid)) == ERROR_SUCCESS);
    path = L"unchanged"; format = tycapture::ImageFormat::Bmp;
    assert(FAILED(tycapture::load_snapshot_settings(key, path, format)));
    assert(path == L"unchanged" && format == tycapture::ImageFormat::Bmp);
    const DWORD wrong_type = 1;
    assert(RegSetValueExW(key, L"Snapshot", 0, REG_DWORD, reinterpret_cast<const BYTE*>(&wrong_type), sizeof(wrong_type)) == ERROR_SUCCESS);
    assert(FAILED(tycapture::load_snapshot_settings(key, path, format)) && path == L"unchanged");
    RegCloseKey(key);
    assert(RegDeleteKeyW(HKEY_CURRENT_USER, name.c_str()) == ERROR_SUCCESS);
}
