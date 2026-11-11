#include "device_settings.h"
#include <cstring>
#include <new>
#include <vector>

namespace tycapture {
namespace {
constexpr DWORD kVersion = 1;
constexpr std::size_t kMaxIdChars = 4096;
constexpr DWORD kHeaderSize = 3 * sizeof(DWORD);
bool valid_id(const std::wstring& id) {
    return id.size() <= kMaxIdChars && id.find(L'\0') == std::wstring::npos;
}
}

HRESULT save_device_settings(HKEY key, const DeviceSettings& settings) {
    if (!key || !valid_id(settings.video_id) || !valid_id(settings.audio_id)) return E_INVALIDARG;
    try {
        const DWORD fields[] = {kVersion, static_cast<DWORD>(settings.video_id.size()), static_cast<DWORD>(settings.audio_id.size())};
        std::vector<BYTE> data(kHeaderSize + (settings.video_id.size() + settings.audio_id.size()) * sizeof(wchar_t));
        std::memcpy(data.data(), fields, sizeof(fields));
        const auto video_bytes = settings.video_id.size() * sizeof(wchar_t);
        if (video_bytes) std::memcpy(data.data() + kHeaderSize, settings.video_id.data(), video_bytes);
        if (!settings.audio_id.empty()) std::memcpy(data.data() + kHeaderSize + video_bytes, settings.audio_id.data(), settings.audio_id.size() * sizeof(wchar_t));
        const LSTATUS error = RegSetValueExW(key, L"Devices", 0, REG_BINARY, data.data(), static_cast<DWORD>(data.size()));
        return error == ERROR_SUCCESS ? S_OK : HRESULT_FROM_WIN32(error);
    } catch (const std::bad_alloc&) { return E_OUTOFMEMORY; }
}

HRESULT load_device_settings(HKEY key, DeviceSettings& settings) {
    if (!key) return E_INVALIDARG;
    DWORD type = 0, size = 0;
    LSTATUS error = RegQueryValueExW(key, L"Devices", nullptr, &type, nullptr, &size);
    if (error == ERROR_FILE_NOT_FOUND) return S_FALSE;
    if (error != ERROR_SUCCESS) return HRESULT_FROM_WIN32(error);
    if (type != REG_BINARY || size < kHeaderSize || size > kHeaderSize + 2 * kMaxIdChars * sizeof(wchar_t)) return HRESULT_FROM_WIN32(ERROR_INVALID_DATA);
    try {
        std::vector<BYTE> data(size);
        error = RegQueryValueExW(key, L"Devices", nullptr, &type, data.data(), &size);
        if (error != ERROR_SUCCESS) return HRESULT_FROM_WIN32(error);
        if (type != REG_BINARY || size != data.size()) return HRESULT_FROM_WIN32(ERROR_INVALID_DATA);
        DWORD fields[3]{}; std::memcpy(fields, data.data(), sizeof(fields));
        if (fields[0] != kVersion || fields[1] > kMaxIdChars || fields[2] > kMaxIdChars ||
            size != kHeaderSize + (fields[1] + fields[2]) * sizeof(wchar_t)) return HRESULT_FROM_WIN32(ERROR_INVALID_DATA);
        DeviceSettings parsed{std::wstring(fields[1], L'\0'), std::wstring(fields[2], L'\0')};
        if (fields[1]) std::memcpy(parsed.video_id.data(), data.data() + kHeaderSize, fields[1] * sizeof(wchar_t));
        if (fields[2]) std::memcpy(parsed.audio_id.data(), data.data() + kHeaderSize + fields[1] * sizeof(wchar_t), fields[2] * sizeof(wchar_t));
        if (!valid_id(parsed.video_id) || !valid_id(parsed.audio_id)) return HRESULT_FROM_WIN32(ERROR_INVALID_DATA);
        settings = std::move(parsed);
        return S_OK;
    } catch (const std::bad_alloc&) { return E_OUTOFMEMORY; }
}
}
