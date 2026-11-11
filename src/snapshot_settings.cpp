#include "snapshot_settings.h"
#include <cstring>
#include <new>
#include <vector>

namespace tycapture {
namespace {
constexpr DWORD kVersion = 1;
constexpr size_t kHeaderBytes = 2 * sizeof(DWORD);
constexpr size_t kMaxPathChars = 32767;
bool valid_format(ImageFormat format) {
    return format == ImageFormat::Bmp || format == ImageFormat::Png || format == ImageFormat::Jpeg;
}
}

HRESULT save_snapshot_settings(HKEY key, const std::wstring& path, ImageFormat format) {
    if (!key || path.empty() || path.size() > kMaxPathChars || path.find(L'\0') != std::wstring::npos || !valid_format(format)) return E_INVALIDARG;
    try {
        std::vector<BYTE> bytes(kHeaderBytes + (path.size() + 1) * sizeof(wchar_t));
        const DWORD fields[] = {kVersion, static_cast<DWORD>(format)};
        std::memcpy(bytes.data(), fields, sizeof(fields));
        std::memcpy(bytes.data() + kHeaderBytes, path.c_str(), (path.size() + 1) * sizeof(wchar_t));
        const LSTATUS error = RegSetValueExW(key, L"Snapshot", 0, REG_BINARY, bytes.data(), static_cast<DWORD>(bytes.size()));
        return error == ERROR_SUCCESS ? S_OK : HRESULT_FROM_WIN32(error);
    } catch (const std::bad_alloc&) { return E_OUTOFMEMORY; }
}

HRESULT load_snapshot_settings(HKEY key, std::wstring& path, ImageFormat& format) {
    if (!key) return E_INVALIDARG;
    DWORD type = 0, size = 0;
    LSTATUS error = RegQueryValueExW(key, L"Snapshot", nullptr, &type, nullptr, &size);
    if (error == ERROR_FILE_NOT_FOUND) return S_FALSE;
    if (error != ERROR_SUCCESS) return HRESULT_FROM_WIN32(error);
    if (type != REG_BINARY || size < kHeaderBytes + 2 * sizeof(wchar_t) ||
        size > kHeaderBytes + (kMaxPathChars + 1) * sizeof(wchar_t) || (size - kHeaderBytes) % sizeof(wchar_t)) return HRESULT_FROM_WIN32(ERROR_INVALID_DATA);
    try {
        std::vector<BYTE> bytes(size);
        error = RegQueryValueExW(key, L"Snapshot", nullptr, &type, bytes.data(), &size);
        if (error != ERROR_SUCCESS) return HRESULT_FROM_WIN32(error);
        if (type != REG_BINARY || size != bytes.size()) return HRESULT_FROM_WIN32(ERROR_INVALID_DATA);
        DWORD fields[2]{};
        std::memcpy(fields, bytes.data(), sizeof(fields));
        const auto value = static_cast<ImageFormat>(fields[1]);
        if (fields[0] != kVersion || !valid_format(value)) return HRESULT_FROM_WIN32(ERROR_INVALID_DATA);
        std::wstring parsed((size - kHeaderBytes) / sizeof(wchar_t), L'\0');
        std::memcpy(parsed.data(), bytes.data() + kHeaderBytes, size - kHeaderBytes);
        if (parsed.back() != L'\0' || parsed.find(L'\0') != parsed.size() - 1) return HRESULT_FROM_WIN32(ERROR_INVALID_DATA);
        parsed.pop_back();
        path = std::move(parsed);
        format = value;
        return S_OK;
    } catch (const std::bad_alloc&) { return E_OUTOFMEMORY; }
}

}
