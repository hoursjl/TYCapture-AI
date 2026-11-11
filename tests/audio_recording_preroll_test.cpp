#include "recording_callback.h"
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <wrl/client.h>
#include <string>
#include <vector>

int main() {
    if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) return 1;
    wchar_t directory[MAX_PATH]{};
    if (!GetTempPathW(MAX_PATH, directory)) return 2;
    const std::wstring path = std::wstring(directory) + L"tycapture-preroll-test-" + std::to_wstring(GetCurrentProcessId()) + L".mp4";
    if (GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES) return 3;
    bool owned = false, audio_sample = false; HRESULT hr = E_FAIL;
    {
        tycapture::HevcRecorder recorder;
        const tycapture::PcmAudioFormat audio{44100, 2, 16};
        hr = recorder.start(path, 640, 480, 333333, 2000000, &audio);
        owned = SUCCEEDED(hr);
        if (owned) {
            auto* video = new tycapture::RecordingCallback(recorder, tycapture::RecordingStream::Video);
            auto* sound = new tycapture::RecordingCallback(recorder, tycapture::RecordingStream::Audio, &audio);
            std::vector<unsigned char> pixels(640 * 480 * 3, 80), pcm(88200, 0);
            sound->BufferCB(-0.01, pcm.data(), static_cast<long>(pcm.size()));
            for (int i = 0; i < 15; ++i) video->BufferCB(i / 30.0, pixels.data(), static_cast<long>(pixels.size()));
            sound->Release(); video->Release();
            hr = recorder.stop();
        }
    }
    if (SUCCEEDED(hr) && SUCCEEDED(MFStartup(MF_VERSION))) {
        {
            Microsoft::WRL::ComPtr<IMFSourceReader> reader;
            if (SUCCEEDED(MFCreateSourceReaderFromURL(path.c_str(), nullptr, &reader))) {
                DWORD actual = 0, flags = 0; LONGLONG timestamp = 0; Microsoft::WRL::ComPtr<IMFSample> sample;
                audio_sample = SUCCEEDED(reader->ReadSample(static_cast<DWORD>(MF_SOURCE_READER_FIRST_AUDIO_STREAM), 0, &actual, &flags, &timestamp, &sample)) && sample;
            }
        }
        MFShutdown();
    }
    const bool removed = owned && DeleteFileW(path.c_str());
    bool invalid_reported = false, invalid_removed = false;
    if (removed) {
        tycapture::HevcRecorder recorder;
        const tycapture::PcmAudioFormat audio{44100, 2, 16};
        if (SUCCEEDED(recorder.start(path, 640, 480, 333333, 2000000, &audio))) {
            auto* sound = new tycapture::RecordingCallback(recorder, tycapture::RecordingStream::Audio, &audio);
            unsigned char partial[3]{};
            sound->BufferCB(-0.01, partial, sizeof(partial));
            sound->Release();
            invalid_reported = recorder.stop() == E_INVALIDARG;
            invalid_removed = DeleteFileW(path.c_str()) != FALSE;
        }
    }
    CoUninitialize();
    return SUCCEEDED(hr) && audio_sample && removed && invalid_reported && invalid_removed ? 0 : 4;
}
