#include "recording_settings.h"

namespace tycapture {
namespace {
constexpr DWORD kVersion = 2;
bool valid(const RecordingSettings& settings) {
    return settings.limit_seconds <= 86400 && settings.hevc_mbps <= 100 &&
        (settings.avi_master == AviMaster::None || settings.avi_master == AviMaster::Video || settings.avi_master == AviMaster::Audio);
}
}

HRESULT save_recording_settings(HKEY key, const RecordingSettings& settings) {
    if (!key || !valid(settings)) return E_INVALIDARG;
    const DWORD fields[] = {kVersion, settings.limit_seconds, settings.hevc_mbps, static_cast<DWORD>(settings.avi_master)};
    const LSTATUS error = RegSetValueExW(key, L"Recording", 0, REG_BINARY, reinterpret_cast<const BYTE*>(fields), sizeof(fields));
    return error == ERROR_SUCCESS ? S_OK : HRESULT_FROM_WIN32(error);
}

HRESULT load_recording_settings(HKEY key, RecordingSettings& settings) {
    if (!key) return E_INVALIDARG;
    DWORD fields[4]{}, type = 0, size = sizeof(fields);
    const LSTATUS error = RegQueryValueExW(key, L"Recording", nullptr, &type, reinterpret_cast<BYTE*>(fields), &size);
    if (error == ERROR_FILE_NOT_FOUND) return S_FALSE;
    if (error != ERROR_SUCCESS) return HRESULT_FROM_WIN32(error);
    if (type != REG_BINARY || !((fields[0] == 1 && size == 3 * sizeof(DWORD)) || (fields[0] == kVersion && size == sizeof(fields))))
        return HRESULT_FROM_WIN32(ERROR_INVALID_DATA);
    const RecordingSettings parsed{fields[1], fields[2], fields[0] == 1 ? AviMaster::None : static_cast<AviMaster>(fields[3])};
    if (!valid(parsed)) return HRESULT_FROM_WIN32(ERROR_INVALID_DATA);
    settings = parsed;
    return S_OK;
}
}
