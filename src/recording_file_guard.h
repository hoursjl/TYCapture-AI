#pragma once

#include <windows.h>
#include <string>

namespace tycapture {

class RecordingFileGuard {
public:
    RecordingFileGuard() = default;
    RecordingFileGuard(const RecordingFileGuard&) = delete;
    RecordingFileGuard& operator=(const RecordingFileGuard&) = delete;
    ~RecordingFileGuard() { close(); }

    HRESULT create(const std::wstring& path) {
        if (handle_ != INVALID_HANDLE_VALUE) return HRESULT_FROM_WIN32(ERROR_BUSY);
        handle_ = CreateFileW(path.c_str(), FILE_READ_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
                              nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        return handle_ == INVALID_HANDLE_VALUE ? HRESULT_FROM_WIN32(GetLastError()) : S_OK;
    }

    void close() {
        if (handle_ != INVALID_HANDLE_VALUE) CloseHandle(handle_);
        handle_ = INVALID_HANDLE_VALUE;
    }

private:
    HANDLE handle_ = INVALID_HANDLE_VALUE;
};

}
