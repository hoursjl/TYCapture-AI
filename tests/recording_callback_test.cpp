#include "recording_callback.h"
#include <windows.h>
#include <cassert>
#include <limits>
#include <string>
#include <vector>

int main() {
    assert(SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED)));
    wchar_t directory[MAX_PATH]{};
    assert(GetTempPathW(MAX_PATH, directory));
    const std::wstring path = std::wstring(directory) + L"tycapture-callback-test-" + std::to_wstring(GetCurrentProcessId()) + L".mp4";
    assert(GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES);
    {
        tycapture::HevcRecorder recorder;
        assert(SUCCEEDED(recorder.start(path, 640, 480, 333333, 2000000, nullptr)));
        auto* callback = new tycapture::RecordingCallback(recorder, tycapture::RecordingStream::Video);
        std::vector<unsigned char> pixels(640 * 480 * 3, 80);
        assert(SUCCEEDED(callback->BufferCB(-1.0, pixels.data(), static_cast<long>(pixels.size()))));
        assert(SUCCEEDED(callback->BufferCB((std::numeric_limits<double>::infinity)(), pixels.data(), static_cast<long>(pixels.size()))));
        for (int i = 0; i < 10; ++i)
            assert(SUCCEEDED(callback->BufferCB(i / 30.0, pixels.data(), static_cast<long>(pixels.size()))));
        callback->Release();
        assert(SUCCEEDED(recorder.stop()));
    }
    assert(DeleteFileW(path.c_str()));
    CoUninitialize();
}
