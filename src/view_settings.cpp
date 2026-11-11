#include "view_settings.h"
#include <cstring>
#include <new>
#include <utility>
#include <vector>

namespace tycapture {
namespace {
constexpr DWORD kVersion = 1;
constexpr DWORD kHeaderSize = 5 * sizeof(DWORD);
bool valid(const ViewSettings& value) {
    return value.aspect <= 4 && value.display.size() < CCHDEVICENAME && value.display.find(L'\0') == std::wstring::npos;
}
}

HRESULT save_view_settings(HKEY key, const ViewSettings& settings) {
    if (!key || !valid(settings)) return E_INVALIDARG;
    try {
        const DWORD fields[] = {kVersion, settings.aspect, settings.keep_aspect ? 1u : 0u, settings.topmost ? 1u : 0u, static_cast<DWORD>(settings.display.size())};
        std::vector<BYTE> data(kHeaderSize + settings.display.size() * sizeof(wchar_t));
        std::memcpy(data.data(), fields, sizeof(fields));
        if (!settings.display.empty()) std::memcpy(data.data() + kHeaderSize, settings.display.data(), settings.display.size() * sizeof(wchar_t));
        const LSTATUS error = RegSetValueExW(key, L"View", 0, REG_BINARY, data.data(), static_cast<DWORD>(data.size()));
        return error == ERROR_SUCCESS ? S_OK : HRESULT_FROM_WIN32(error);
    } catch (const std::bad_alloc&) { return E_OUTOFMEMORY; }
}

HRESULT load_view_settings(HKEY key, ViewSettings& settings) {
    if (!key) return E_INVALIDARG;
    DWORD type = 0, size = 0;
    LSTATUS error = RegQueryValueExW(key, L"View", nullptr, &type, nullptr, &size);
    if (error == ERROR_FILE_NOT_FOUND) return S_FALSE;
    if (error != ERROR_SUCCESS) return HRESULT_FROM_WIN32(error);
    if (type != REG_BINARY || size < kHeaderSize || size > kHeaderSize + (CCHDEVICENAME - 1) * sizeof(wchar_t)) return HRESULT_FROM_WIN32(ERROR_INVALID_DATA);
    try {
        std::vector<BYTE> data(size);
        error = RegQueryValueExW(key, L"View", nullptr, &type, data.data(), &size);
        if (error != ERROR_SUCCESS) return HRESULT_FROM_WIN32(error);
        if (type != REG_BINARY || size != data.size()) return HRESULT_FROM_WIN32(ERROR_INVALID_DATA);
        DWORD fields[5]{}; std::memcpy(fields, data.data(), sizeof(fields));
        if (fields[0] != kVersion || fields[1] > 4 || fields[2] > 1 || fields[3] > 1 || fields[4] >= CCHDEVICENAME ||
            size != kHeaderSize + fields[4] * sizeof(wchar_t)) return HRESULT_FROM_WIN32(ERROR_INVALID_DATA);
        ViewSettings parsed{fields[1], fields[2] != 0, fields[3] != 0, std::wstring(fields[4], L'\0')};
        if (fields[4]) std::memcpy(parsed.display.data(), data.data() + kHeaderSize, fields[4] * sizeof(wchar_t));
        if (!valid(parsed)) return HRESULT_FROM_WIN32(ERROR_INVALID_DATA);
        settings = std::move(parsed);
        return S_OK;
    } catch (const std::bad_alloc&) { return E_OUTOFMEMORY; }
}

HRESULT save_renderer_settings(HKEY key, const RendererSettings& settings) {
    if (!key || (settings.crosshair && !settings.windowless)) return E_INVALIDARG;
    const DWORD flags = (settings.windowless ? 1u : 0u) | (settings.crosshair ? 2u : 0u);
    const LSTATUS error = RegSetValueExW(key, L"RendererOptions", 0, REG_DWORD, reinterpret_cast<const BYTE*>(&flags), sizeof(flags));
    return error == ERROR_SUCCESS ? S_OK : HRESULT_FROM_WIN32(error);
}

HRESULT load_renderer_settings(HKEY key, RendererSettings& settings) {
    if (!key) return E_INVALIDARG;
    DWORD flags = 0, type = 0, size = sizeof(flags);
    const LSTATUS error = RegQueryValueExW(key, L"RendererOptions", nullptr, &type, reinterpret_cast<BYTE*>(&flags), &size);
    if (error == ERROR_FILE_NOT_FOUND) return S_FALSE;
    if (error != ERROR_SUCCESS) return HRESULT_FROM_WIN32(error);
    if (type != REG_DWORD || size != sizeof(flags) || (flags & ~3u) || flags == 2) return HRESULT_FROM_WIN32(ERROR_INVALID_DATA);
    settings = {(flags & 1u) != 0, (flags & 2u) != 0};
    return S_OK;
}

HRESULT save_overlay_settings(HKEY key, const OverlaySettings& settings) {
    if (!key || settings.path.size() > 32767 || settings.path.find(L'\0') != std::wstring::npos) return E_INVALIDARG;
    try {
        const DWORD fields[] = {1, settings.opacity, static_cast<DWORD>(settings.path.size())};
        std::vector<BYTE> data(sizeof(fields) + settings.path.size() * sizeof(wchar_t));
        std::memcpy(data.data(), fields, sizeof(fields));
        if (!settings.path.empty()) std::memcpy(data.data() + sizeof(fields), settings.path.data(), settings.path.size() * sizeof(wchar_t));
        const LSTATUS error = RegSetValueExW(key, L"Overlay", 0, REG_BINARY, data.data(), static_cast<DWORD>(data.size()));
        return error == ERROR_SUCCESS ? S_OK : HRESULT_FROM_WIN32(error);
    } catch (const std::bad_alloc&) { return E_OUTOFMEMORY; }
}

HRESULT load_overlay_settings(HKEY key, OverlaySettings& settings) {
    if (!key) return E_INVALIDARG;
    DWORD type = 0, size = 0;
    LSTATUS error = RegQueryValueExW(key, L"Overlay", nullptr, &type, nullptr, &size);
    if (error == ERROR_FILE_NOT_FOUND) return S_FALSE;
    if (error != ERROR_SUCCESS) return HRESULT_FROM_WIN32(error);
    constexpr DWORD header = 3 * sizeof(DWORD);
    if (type != REG_BINARY || size < header || size > header + 32767 * sizeof(wchar_t)) return HRESULT_FROM_WIN32(ERROR_INVALID_DATA);
    try {
        std::vector<BYTE> data(size);
        error = RegQueryValueExW(key, L"Overlay", nullptr, &type, data.data(), &size);
        if (error != ERROR_SUCCESS) return HRESULT_FROM_WIN32(error);
        if (type != REG_BINARY || size != data.size()) return HRESULT_FROM_WIN32(ERROR_INVALID_DATA);
        DWORD fields[3]{}; std::memcpy(fields, data.data(), sizeof(fields));
        if (fields[0] != 1 || fields[1] > 255 || fields[2] > 32767 || size != header + fields[2] * sizeof(wchar_t)) return HRESULT_FROM_WIN32(ERROR_INVALID_DATA);
        OverlaySettings parsed{std::wstring(fields[2], L'\0'), static_cast<unsigned char>(fields[1])};
        if (fields[2]) std::memcpy(parsed.path.data(), data.data() + header, fields[2] * sizeof(wchar_t));
        if (parsed.path.find(L'\0') != std::wstring::npos) return HRESULT_FROM_WIN32(ERROR_INVALID_DATA);
        settings = std::move(parsed);
        return S_OK;
    } catch (const std::bad_alloc&) { return E_OUTOFMEMORY; }
}
}
