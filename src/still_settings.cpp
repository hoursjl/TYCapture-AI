#include "still_settings.h"

namespace tycapture {
HRESULT save_still_settings(HKEY key, const StillSettings& settings) {
    if (!key) return E_INVALIDARG;
    const DWORD flags = (settings.during_recording ? 1u : 0u) | (settings.timed ? 2u : 0u);
    const LSTATUS error = RegSetValueExW(key, L"StillOptions", 0, REG_DWORD, reinterpret_cast<const BYTE*>(&flags), sizeof(flags));
    return error == ERROR_SUCCESS ? S_OK : HRESULT_FROM_WIN32(error);
}

HRESULT load_still_settings(HKEY key, StillSettings& settings) {
    if (!key) return E_INVALIDARG;
    DWORD flags = 0, type = 0, size = sizeof(flags);
    const LSTATUS error = RegQueryValueExW(key, L"StillOptions", nullptr, &type, reinterpret_cast<BYTE*>(&flags), &size);
    if (error == ERROR_FILE_NOT_FOUND) return S_FALSE;
    if (error != ERROR_SUCCESS) return HRESULT_FROM_WIN32(error);
    if (type != REG_DWORD || size != sizeof(flags) || (flags & ~3u)) return HRESULT_FROM_WIN32(ERROR_INVALID_DATA);
    settings = {(flags & 1u) != 0, (flags & 2u) != 0};
    return S_OK;
}

HRESULT save_external_still_setting(HKEY key, bool enabled) {
    if (!key) return E_INVALIDARG;
    const DWORD value = enabled ? 1u : 0u;
    const LSTATUS error = RegSetValueExW(key, L"ExternalStillDuringRecording", 0, REG_DWORD, reinterpret_cast<const BYTE*>(&value), sizeof(value));
    return error == ERROR_SUCCESS ? S_OK : HRESULT_FROM_WIN32(error);
}

HRESULT load_external_still_setting(HKEY key, bool& enabled) {
    if (!key) return E_INVALIDARG;
    DWORD value = 0, type = 0, size = sizeof(value);
    const LSTATUS error = RegQueryValueExW(key, L"ExternalStillDuringRecording", nullptr, &type, reinterpret_cast<BYTE*>(&value), &size);
    if (error == ERROR_FILE_NOT_FOUND) return S_FALSE;
    if (error != ERROR_SUCCESS) return HRESULT_FROM_WIN32(error);
    if (type != REG_DWORD || size != sizeof(value) || value > 1) return HRESULT_FROM_WIN32(ERROR_INVALID_DATA);
    enabled = value != 0;
    return S_OK;
}
}
