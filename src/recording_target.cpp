#include "recording_target.h"
#include <shlwapi.h>
#include <cstring>
#include <new>
#include <vector>

namespace tycapture {
namespace {
constexpr DWORD kVersion = 1;
constexpr std::size_t kHeaderBytes = 2 * sizeof(DWORD);
constexpr std::size_t kMaxPath = 32760;
bool valid(const RecordingTarget& target) {
    if (target.path.empty() || target.path.size() > kMaxPath || target.path.find(L'\0') != std::wstring::npos || PathIsRelativeW(target.path.c_str())) return false;
    const wchar_t* ext = PathFindExtensionW(target.path.c_str());
    const wchar_t* expected = target.format == RecordingFormat::Avi ? L".avi" :
        target.format == RecordingFormat::Wmv9 ? L".wmv" : target.format == RecordingFormat::HevcMp4 ? L".mp4" : nullptr;
    return expected && _wcsicmp(ext, expected) == 0;
}
}
HRESULT save_recording_target(HKEY key, const RecordingTarget& target) {
    if (!key || !valid(target)) return E_INVALIDARG;
    try {
        std::vector<BYTE> data(kHeaderBytes + (target.path.size() + 1) * sizeof(wchar_t));
        const DWORD fields[] = {kVersion, static_cast<DWORD>(target.format)};
        std::memcpy(data.data(), fields, sizeof(fields));
        std::memcpy(data.data() + kHeaderBytes, target.path.c_str(), (target.path.size() + 1) * sizeof(wchar_t));
        const LSTATUS error = RegSetValueExW(key, L"RecordingTarget", 0, REG_BINARY, data.data(), static_cast<DWORD>(data.size()));
        return error == ERROR_SUCCESS ? S_OK : HRESULT_FROM_WIN32(error);
    } catch (const std::bad_alloc&) { return E_OUTOFMEMORY; }
}
HRESULT load_recording_target(HKEY key, RecordingTarget& target) {
    if (!key) return E_INVALIDARG;
    DWORD type = 0, size = 0;
    LSTATUS error = RegQueryValueExW(key, L"RecordingTarget", nullptr, &type, nullptr, &size);
    if (error == ERROR_FILE_NOT_FOUND) return S_FALSE;
    if (error != ERROR_SUCCESS) return HRESULT_FROM_WIN32(error);
    if (type != REG_BINARY || size < kHeaderBytes + 2 * sizeof(wchar_t) || size > kHeaderBytes + (kMaxPath + 1) * sizeof(wchar_t) ||
        (size - kHeaderBytes) % sizeof(wchar_t)) return HRESULT_FROM_WIN32(ERROR_INVALID_DATA);
    try {
        std::vector<BYTE> data(size);
        error = RegQueryValueExW(key, L"RecordingTarget", nullptr, &type, data.data(), &size);
        if (error != ERROR_SUCCESS) return HRESULT_FROM_WIN32(error);
        if (type != REG_BINARY || size != data.size()) return HRESULT_FROM_WIN32(ERROR_INVALID_DATA);
        DWORD fields[2]{}; std::memcpy(fields, data.data(), sizeof(fields));
        std::wstring path((size - kHeaderBytes) / sizeof(wchar_t), L'\0');
        std::memcpy(path.data(), data.data() + kHeaderBytes, size - kHeaderBytes);
        if (fields[0] != kVersion || path.back() != L'\0' || path.find(L'\0') != path.size() - 1) return HRESULT_FROM_WIN32(ERROR_INVALID_DATA);
        path.pop_back();
        RecordingTarget parsed{std::move(path), static_cast<RecordingFormat>(fields[1])};
        if (!valid(parsed)) return HRESULT_FROM_WIN32(ERROR_INVALID_DATA);
        target = std::move(parsed);
        return S_OK;
    } catch (const std::bad_alloc&) { return E_OUTOFMEMORY; }
}
HRESULT next_recording_path(const RecordingTarget& target, std::wstring& path) {
    if (!valid(target)) return E_INVALIDARG;
    try {
        const auto dot = static_cast<std::size_t>(PathFindExtensionW(target.path.c_str()) - target.path.c_str());
        for (unsigned int number = 1; number <= 999999; ++number) {
            wchar_t suffix[16]{}; swprintf_s(suffix, L"_%06u", number);
            const std::wstring candidate = target.path.substr(0, dot) + suffix + target.path.substr(dot);
            if (GetFileAttributesW(candidate.c_str()) != INVALID_FILE_ATTRIBUTES) continue;
            const DWORD error = GetLastError();
            if (error == ERROR_FILE_NOT_FOUND) { path = candidate; return S_OK; }
            return HRESULT_FROM_WIN32(error);
        }
        return HRESULT_FROM_WIN32(ERROR_FILE_EXISTS);
    } catch (const std::bad_alloc&) { return E_OUTOFMEMORY; }
}
}
