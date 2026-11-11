#include "numbered_snapshot.h"
#include <wrl/client.h>

namespace tycapture {

HRESULT save_numbered_snapshot(const VideoFrame& frame, ImageFormat format, const std::wstring& base_path, std::wstring& saved_path) {
    saved_path.clear();
    const size_t separator = base_path.find_last_of(L"\\/");
    const size_t dot = base_path.find_last_of(L'.');
    if (base_path.empty() || dot == std::wstring::npos || dot == base_path.size() - 1 ||
        (separator != std::wstring::npos && dot <= separator + 1)) return E_INVALIDARG;
    Microsoft::WRL::ComPtr<IStream> stream;
    HRESULT hr = CreateStreamOnHGlobal(nullptr, TRUE, &stream);
    if (SUCCEEDED(hr)) hr = encode_image(frame, format, stream.Get());
    STATSTG info{};
    if (SUCCEEDED(hr)) hr = stream->Stat(&info, STATFLAG_NONAME);
    if (FAILED(hr)) return hr;
    if (info.cbSize.HighPart || info.cbSize.LowPart == 0) return E_FAIL;
    HGLOBAL memory = nullptr;
    hr = GetHGlobalFromStream(stream.Get(), &memory);
    if (FAILED(hr)) return hr;
    auto* bytes = static_cast<const unsigned char*>(GlobalLock(memory));
    if (!bytes) return E_OUTOFMEMORY;
    HANDLE file = INVALID_HANDLE_VALUE;
    std::wstring path;
    for (unsigned int number = 1; number <= 999999; ++number) {
        wchar_t suffix[16]{};
        swprintf_s(suffix, L"_%06u", number);
        path = base_path.substr(0, dot) + suffix + base_path.substr(dot);
        file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file != INVALID_HANDLE_VALUE) break;
        const DWORD error = GetLastError();
        if (error != ERROR_FILE_EXISTS && error != ERROR_ALREADY_EXISTS) { hr = HRESULT_FROM_WIN32(error); break; }
    }
    if (file == INVALID_HANDLE_VALUE && SUCCEEDED(hr)) hr = HRESULT_FROM_WIN32(ERROR_FILE_EXISTS);
    if (file != INVALID_HANDLE_VALUE) {
        DWORD written = 0;
        if (!WriteFile(file, bytes, info.cbSize.LowPart, &written, nullptr)) hr = HRESULT_FROM_WIN32(GetLastError());
        else if (written != info.cbSize.LowPart) hr = STG_E_MEDIUMFULL;
        if (!CloseHandle(file) && SUCCEEDED(hr)) hr = HRESULT_FROM_WIN32(GetLastError());
        if (FAILED(hr)) DeleteFileW(path.c_str());
        else saved_path = path;
    }
    GlobalUnlock(memory);
    return hr;
}

}
