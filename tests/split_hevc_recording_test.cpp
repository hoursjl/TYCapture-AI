#include "split_hevc_recording.h"
#include <windows.h>
#include <mfapi.h>
#include <mfreadwrite.h>
#include <wrl/client.h>
#include <cassert>
#include <string>
#include <vector>

int main() {
    assert(SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED)));
    wchar_t dir[MAX_PATH]{}; assert(GetTempPathW(MAX_PATH, dir));
    const std::wstring path = std::wstring(dir) + L"tycapture-split-recording-" + std::to_wstring(GetCurrentProcessId()) + L".mp4";
    assert(GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES);
    tycapture::SplitHevcRecording recording;
    const tycapture::PcmAudioFormat audio{48000, 2, 16};
    assert(recording.start(path, 640, 480, 333333, 2000000, &audio, 0, 1000000) == E_INVALIDARG);
    assert(SUCCEEDED(recording.start(path, 640, 480, 333333, 2000000, &audio, 10, 1000000)));
    assert(recording.status() == S_OK);
    tycapture::VideoFrame frame{};
    frame.width = 640; frame.height = 480; frame.stride = 1920;
    frame.pixels.assign(640 * 480 * 3, 64); frame.sequence = 1;
    const std::vector<unsigned char> sound(6400, 0);
    assert(recording.video(9, 1000000, frame) == HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH));
    assert(recording.video(10, 999999, frame) == E_INVALIDARG);
    assert(SUCCEEDED(recording.video(10, 1000000, frame)));
    assert(recording.video(10, 1000000, frame) == E_INVALIDARG);
    assert(recording.audio(10, 1000000, sound.data(), 3) == E_INVALIDARG);
    assert(SUCCEEDED(recording.audio(10, 1000000, sound.data(), sound.size())));
    assert(recording.audio(10, 1000000, sound.data(), sound.size()) == E_INVALIDARG);
    for (int i = 1; i < 15; ++i) {
        assert(SUCCEEDED(recording.video(10, 1000000 + static_cast<long long>(i) * 333333, frame)));
        assert(SUCCEEDED(recording.audio(10, 1000000 + static_cast<long long>(i) * 333333, sound.data(), sound.size())));
    }
    assert(SUCCEEDED(recording.stop()));
    assert(recording.status() == VFW_E_NOT_CONNECTED);
    assert(recording.video(10, 6000000, frame) == VFW_E_NOT_CONNECTED);
    assert(SUCCEEDED(MFStartup(MF_VERSION)));
    {
        Microsoft::WRL::ComPtr<IMFSourceReader> reader;
        assert(SUCCEEDED(MFCreateSourceReaderFromURL(path.c_str(), nullptr, &reader)));
        for (const DWORD stream : {static_cast<DWORD>(MF_SOURCE_READER_FIRST_VIDEO_STREAM), static_cast<DWORD>(MF_SOURCE_READER_FIRST_AUDIO_STREAM)}) {
            DWORD actual = 0, flags = 0; LONGLONG time = 0; Microsoft::WRL::ComPtr<IMFSample> sample;
            assert(SUCCEEDED(reader->ReadSample(stream, 0, &actual, &flags, &time, &sample)) && sample);
        }
    }
    MFShutdown();
    assert(DeleteFileW(path.c_str()));
    CoUninitialize();
}
