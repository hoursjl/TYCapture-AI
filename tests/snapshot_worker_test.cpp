#include "snapshot_worker.h"
#include <cassert>

int main() {
    HANDLE entered = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    HANDLE release = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    assert(entered && release);
    {
        tycapture::SnapshotWorker worker([&](const tycapture::VideoFrame&, tycapture::ImageFormat, const std::wstring&, std::wstring& path) {
            SetEvent(entered);
            WaitForSingleObject(release, INFINITE);
            path = L"complete.png";
            return S_OK;
        });
        tycapture::VideoFrame frame{};
        assert(SUCCEEDED(worker.start(std::move(frame), tycapture::ImageFormat::Png, L"image.png", 42)));
        assert(WaitForSingleObject(entered, 5000) == WAIT_OBJECT_0);
        tycapture::SnapshotResult result{};
        assert(!worker.poll(result));
        assert(worker.busy());
        tycapture::VideoFrame other{};
        assert(worker.start(std::move(other), tycapture::ImageFormat::Png, L"image.png", 43) == HRESULT_FROM_WIN32(ERROR_BUSY));
        SetEvent(release);
        for (int i = 0; i < 500 && !worker.poll(result); ++i) Sleep(10);
        assert(result.generation == 42 && result.hr == S_OK && result.path == L"complete.png" && !worker.busy());
    }
    CloseHandle(entered);
    CloseHandle(release);
    {
        bool called = false;
        tycapture::SnapshotWorker worker([&](const tycapture::VideoFrame&, tycapture::ImageFormat, const std::wstring&, std::wstring&) {
            called = true; return S_OK;
        });
        tycapture::VideoFrame invalid{};
        assert(SUCCEEDED(worker.start(std::move(invalid), tycapture::ImageFormat::Png, L"image.png", 44, true)));
        tycapture::SnapshotResult result{};
        for (int i = 0; i < 500 && !worker.poll(result); ++i) Sleep(10);
        assert(result.generation == 44 && result.hr == E_INVALIDARG && !called);
    }
}
