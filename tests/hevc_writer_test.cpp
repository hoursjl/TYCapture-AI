#include "hevc_writer.h"
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <wrl/client.h>
#include <cassert>
#include <string>
#include <vector>
#include <type_traits>

static_assert(!std::is_copy_constructible_v<tycapture::HevcWriter>);
static_assert(!std::is_copy_assignable_v<tycapture::HevcWriter>);

int main() {
    assert(SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED)));
    wchar_t directory[MAX_PATH]{};
    assert(GetTempPathW(MAX_PATH, directory));
    const std::wstring path = std::wstring(directory) + L"tycapture-hevc-test-" + std::to_wstring(GetCurrentProcessId()) + L".mp4";
    assert(GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES);
    {
        tycapture::HevcWriter writer;
        assert(writer.open(path, 0, 480, 333333, 2000000) == E_INVALIDARG);
        assert(GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES);
        assert(SUCCEEDED(writer.open(path, 640, 480, 333333, 2000000)));
        const std::wstring renamed = path + L".renamed";
        assert(!DeleteFileW(path.c_str()) && GetLastError() == ERROR_SHARING_VIOLATION);
        assert(!MoveFileW(path.c_str(), renamed.c_str()) && GetLastError() == ERROR_SHARING_VIOLATION);
        tycapture::HevcWriter collision;
        assert(collision.open(path, 640, 480, 333333, 2000000) == HRESULT_FROM_WIN32(ERROR_FILE_EXISTS));
        std::vector<unsigned char> frame(640 * 480 * 3, 64);
        assert(writer.write_video(frame.data(), frame.size() - 1, 0) == E_INVALIDARG);
        for (int i = 0; i < 30; ++i) {
            frame[0] = static_cast<unsigned char>(i);
            assert(SUCCEEDED(writer.write_video(frame.data(), frame.size(), static_cast<long long>(i) * 333333)));
        }
        assert(writer.write_video(frame.data(), frame.size(), 29LL * 333333) == E_INVALIDARG);
        assert(SUCCEEDED(writer.finish()));
        assert(FAILED(writer.write_video(frame.data(), frame.size(), 10000000)));
    }
    assert(SUCCEEDED(MFStartup(MF_VERSION)));
    {
        Microsoft::WRL::ComPtr<IMFSourceReader> reader;
        assert(SUCCEEDED(MFCreateSourceReaderFromURL(path.c_str(), nullptr, &reader)));
        Microsoft::WRL::ComPtr<IMFMediaType> type;
        assert(SUCCEEDED(reader->GetNativeMediaType(static_cast<DWORD>(MF_SOURCE_READER_FIRST_VIDEO_STREAM), 0, &type)));
        GUID subtype{};
        assert(SUCCEEDED(type->GetGUID(MF_MT_SUBTYPE, &subtype)) && subtype == MFVideoFormat_HEVC);
        DWORD actual = 0, flags = 0; LONGLONG timestamp = 0;
        Microsoft::WRL::ComPtr<IMFSample> sample;
        assert(SUCCEEDED(reader->ReadSample(static_cast<DWORD>(MF_SOURCE_READER_FIRST_VIDEO_STREAM), 0, &actual, &flags, &timestamp, &sample)) && sample);
    }
    MFShutdown();
    assert(DeleteFileW(path.c_str()));
    const std::wstring av_path = std::wstring(directory) + L"tycapture-hevc-av-test-" + std::to_wstring(GetCurrentProcessId()) + L".mp4";
    assert(GetFileAttributesW(av_path.c_str()) == INVALID_FILE_ATTRIBUTES);
    {
        tycapture::HevcWriter writer;
        const tycapture::PcmAudioFormat audio{48000, 2, 16};
        const tycapture::PcmAudioFormat unsupported{48000, 2, 24};
        assert(writer.open(av_path, 640, 480, 333333, 2000000, &unsupported) == E_INVALIDARG);
        assert(GetFileAttributesW(av_path.c_str()) == INVALID_FILE_ATTRIBUTES);
        assert(SUCCEEDED(writer.open(av_path, 640, 480, 333333, 2000000, &audio)));
        const std::vector<unsigned char> frame(640 * 480 * 3, 64);
        const std::vector<unsigned char> sound(1600 * 2 * 2, 0);
        assert(writer.write_audio(sound.data(), sound.size() - 1, 0, 333333) == E_INVALIDARG);
        for (int i = 0; i < 30; ++i) {
            const long long timestamp = static_cast<long long>(i) * 333333;
            assert(SUCCEEDED(writer.write_video(frame.data(), frame.size(), timestamp)));
            assert(SUCCEEDED(writer.write_audio(sound.data(), sound.size(), timestamp, 333333)));
        }
        assert(SUCCEEDED(writer.finish()));
    }
    assert(SUCCEEDED(MFStartup(MF_VERSION)));
    {
        Microsoft::WRL::ComPtr<IMFSourceReader> reader;
        assert(SUCCEEDED(MFCreateSourceReaderFromURL(av_path.c_str(), nullptr, &reader)));
        Microsoft::WRL::ComPtr<IMFMediaType> type;
        assert(SUCCEEDED(reader->GetNativeMediaType(static_cast<DWORD>(MF_SOURCE_READER_FIRST_AUDIO_STREAM), 0, &type)));
        GUID subtype{};
        assert(SUCCEEDED(type->GetGUID(MF_MT_SUBTYPE, &subtype)) && subtype == MFAudioFormat_AAC);
        DWORD actual = 0, flags = 0; LONGLONG timestamp = 0;
        Microsoft::WRL::ComPtr<IMFSample> sample;
        assert(SUCCEEDED(reader->ReadSample(static_cast<DWORD>(MF_SOURCE_READER_FIRST_AUDIO_STREAM), 0, &actual, &flags, &timestamp, &sample)) && sample);
        Microsoft::WRL::ComPtr<IMFMediaType> pcm;
        assert(SUCCEEDED(MFCreateMediaType(&pcm)));
        assert(SUCCEEDED(pcm->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio)));
        assert(SUCCEEDED(pcm->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM)));
        assert(SUCCEEDED(reader->SetCurrentMediaType(static_cast<DWORD>(MF_SOURCE_READER_FIRST_AUDIO_STREAM), nullptr, pcm.Get())));
        sample.Reset();
        assert(SUCCEEDED(reader->ReadSample(static_cast<DWORD>(MF_SOURCE_READER_FIRST_AUDIO_STREAM), 0, &actual, &flags, &timestamp, &sample)) && sample);
        DWORD bytes = 0;
        assert(SUCCEEDED(sample->GetTotalLength(&bytes)) && bytes > 0);
    }
    MFShutdown();
    assert(DeleteFileW(av_path.c_str()));
    CoUninitialize();
}
