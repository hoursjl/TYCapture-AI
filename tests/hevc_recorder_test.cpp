#include "hevc_recorder.h"
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <wrl/client.h>
#include <cassert>
#include <string>
#include <vector>

int main() {
    assert(SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED)));
    {
        tycapture::HevcRecorder invalid;
        assert(invalid.start(L"invalid.mp4", 0, 480, 333333, 2000000, nullptr) == E_INVALIDARG);
        assert(invalid.status() == E_INVALIDARG);
    }
    wchar_t directory[MAX_PATH]{};
    assert(GetTempPathW(MAX_PATH, directory));
    const std::wstring path = std::wstring(directory) + L"tycapture-recorder-test-" + std::to_wstring(GetCurrentProcessId()) + L".mp4";
    assert(GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES);
    {
        tycapture::HevcRecorder recorder;
        const tycapture::PcmAudioFormat audio{48000, 2, 16};
        assert(SUCCEEDED(recorder.start(path, 640, 480, 333333, 2000000, &audio, false)));
        const std::vector<unsigned char> frame(640 * 480 * 3, 64), sound(6400, 0);
        for (int i = 0; i < 30; ++i) {
            const auto timestamp = static_cast<long long>(i) * 333333;
            assert(SUCCEEDED(recorder.submit(tycapture::RecordingStream::Video, timestamp, frame.data(), frame.size())));
            assert(SUCCEEDED(recorder.submit(tycapture::RecordingStream::Audio, timestamp, sound.data(), sound.size())));
        }
        assert(SUCCEEDED(recorder.stop()));
        assert(FAILED(recorder.submit(tycapture::RecordingStream::Video, 10000000, frame.data(), frame.size())));
    }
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
    {
        tycapture::HevcRecorder collision;
        assert(collision.start(path, 640, 480, 333333, 2000000, nullptr) == HRESULT_FROM_WIN32(ERROR_FILE_EXISTS));
        assert(collision.status() == HRESULT_FROM_WIN32(ERROR_FILE_EXISTS));
    }
    assert(DeleteFileW(path.c_str()));
    {
        tycapture::HevcRecorder recorder;
        assert(SUCCEEDED(recorder.start(path, 640, 480, 333333, 2000000, nullptr)));
        const unsigned char invalid[] = {0};
        assert(SUCCEEDED(recorder.submit(tycapture::RecordingStream::Video, 0, invalid, sizeof(invalid))));
        assert(recorder.stop() == E_INVALIDARG);
        assert(recorder.status() == E_INVALIDARG);
    }
    assert(DeleteFileW(path.c_str()));
    CoUninitialize();
}
