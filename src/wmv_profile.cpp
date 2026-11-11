#include "wmv_profile.h"
#include <wrl/client.h>
#include <algorithm>
#include <limits>
#include <new>
#include <vector>

using Microsoft::WRL::ComPtr;

namespace tycapture {
namespace {
HRESULT media_type(IWMStreamConfig* stream, ComPtr<IWMMediaProps>& props, std::vector<BYTE>& buffer, WM_MEDIA_TYPE*& type) {
    HRESULT hr = stream->QueryInterface(IID_PPV_ARGS(&props));
    DWORD bytes = 0;
    if (SUCCEEDED(hr)) hr = props->GetMediaType(nullptr, &bytes);
    if (FAILED(hr)) return hr;
    if (bytes < sizeof(WM_MEDIA_TYPE) || bytes > 1024 * 1024) return E_UNEXPECTED;
    try { buffer.resize(bytes); } catch (const std::bad_alloc&) { return E_OUTOFMEMORY; }
    type = reinterpret_cast<WM_MEDIA_TYPE*>(buffer.data());
    return props->GetMediaType(type, &bytes);
}

HRESULT set_stream_identity(IWMStreamConfig* stream, WORD number, wchar_t* name) {
    HRESULT hr = stream->SetStreamNumber(number);
    if (SUCCEEDED(hr)) hr = stream->SetStreamName(name);
    if (SUCCEEDED(hr)) hr = stream->SetConnectionName(name);
    return hr;
}
}

HRESULT create_wmv9_profile(long width, long height, long long interval, bool audio, IWMProfile** result) {
    if (!result) return E_POINTER;
    *result = nullptr;
    if (width <= 0 || height <= 0 || width > 8192 || height > 8192 || (width & 1) || (height & 1) || interval <= 0 || interval > 100000000) return E_INVALIDARG;
    struct Runtime {
        HMODULE module = LoadLibraryExW(L"wmvcore.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        DWORD error = module ? ERROR_SUCCESS : GetLastError();
    };
    static const Runtime runtime;
    if (!runtime.module) return HRESULT_FROM_WIN32(runtime.error);
    using CreateProfileManager = HRESULT (WINAPI*)(IWMProfileManager**);
    const auto create_manager = reinterpret_cast<CreateProfileManager>(GetProcAddress(runtime.module, "WMCreateProfileManager"));
    if (!create_manager) { const DWORD error = GetLastError(); return error ? HRESULT_FROM_WIN32(error) : E_FAIL; }
    ComPtr<IWMProfileManager> manager;
    HRESULT hr = create_manager(&manager);
    ComPtr<IWMCodecInfo> codecs;
    if (SUCCEEDED(hr)) hr = manager.As(&codecs);
    ComPtr<IWMProfile> profile;
    if (SUCCEEDED(hr)) hr = manager->CreateEmptyProfile(WMT_VER_9_0, &profile);
    DWORD count = 0;
    if (SUCCEEDED(hr)) hr = codecs->GetCodecInfoCount(WMMEDIATYPE_Video, &count);
    ComPtr<IWMStreamConfig> video_stream;
    ComPtr<IWMMediaProps> video_props;
    std::vector<BYTE> video_buffer;
    WM_MEDIA_TYPE* video_type = nullptr;
    for (DWORD i = 0; SUCCEEDED(hr) && i < count && !video_stream; ++i) {
        ComPtr<IWMStreamConfig> candidate;
        if (FAILED(codecs->GetCodecFormat(WMMEDIATYPE_Video, i, 0, &candidate))) continue;
        ComPtr<IWMMediaProps> props;
        std::vector<BYTE> buffer;
        WM_MEDIA_TYPE* type = nullptr;
        if (SUCCEEDED(media_type(candidate.Get(), props, buffer, type)) && type->subtype == WMMEDIASUBTYPE_WMV3 &&
            type->pbFormat && type->cbFormat >= sizeof(WMVIDEOINFOHEADER)) {
            video_stream = candidate;
            video_props = props;
            video_buffer = std::move(buffer);
            video_type = reinterpret_cast<WM_MEDIA_TYPE*>(video_buffer.data());
        }
    }
    if (SUCCEEDED(hr) && !video_stream) hr = HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
    if (SUCCEEDED(hr)) {
        auto* video = reinterpret_cast<WMVIDEOINFOHEADER*>(video_type->pbFormat);
        const auto raw_bitrate = static_cast<unsigned long long>(width) * height * 10000000ULL / static_cast<unsigned long long>(interval) / 8;
        const DWORD bitrate = static_cast<DWORD>((std::max)(500000ULL, (std::min)(raw_bitrate, 12000000ULL)));
        video->bmiHeader.biWidth = width;
        video->bmiHeader.biHeight = height;
        video->bmiHeader.biSizeImage = 0;
        video->dwBitRate = bitrate;
        video->AvgTimePerFrame = interval;
        hr = video_props->SetMediaType(video_type);
        if (SUCCEEDED(hr)) hr = video_stream->SetBitrate(bitrate);
        if (SUCCEEDED(hr)) hr = video_stream->SetBufferWindow(3000);
        // Enable inter-frame compression instead of the codec's all-intra default.
        ComPtr<IWMVideoMediaProps> encoding;
        if (SUCCEEDED(hr)) hr = video_props.As(&encoding);
        if (SUCCEEDED(hr)) hr = encoding->SetMaxKeyFrameSpacing(30000000LL);
        wchar_t name[] = L"Video";
        if (SUCCEEDED(hr)) hr = set_stream_identity(video_stream.Get(), 1, name);
        if (SUCCEEDED(hr)) hr = profile->AddStream(video_stream.Get());
    }
    if (SUCCEEDED(hr) && audio) {
        hr = codecs->GetCodecInfoCount(WMMEDIATYPE_Audio, &count);
        ComPtr<IWMStreamConfig> chosen;
        unsigned long long best = (std::numeric_limits<unsigned long long>::max)();
        for (DWORD i = 0; SUCCEEDED(hr) && i < count; ++i) {
            DWORD formats = 0;
            if (FAILED(codecs->GetCodecFormatCount(WMMEDIATYPE_Audio, i, &formats))) continue;
            for (DWORD j = 0; j < formats; ++j) {
                ComPtr<IWMStreamConfig> candidate;
                if (FAILED(codecs->GetCodecFormat(WMMEDIATYPE_Audio, i, j, &candidate))) continue;
                ComPtr<IWMMediaProps> props; std::vector<BYTE> buffer; WM_MEDIA_TYPE* type = nullptr;
                if (FAILED(media_type(candidate.Get(), props, buffer, type)) || type->subtype.Data1 != 0x161 || !type->pbFormat || type->cbFormat < sizeof(WAVEFORMATEX)) continue;
                const auto* wave = reinterpret_cast<WAVEFORMATEX*>(type->pbFormat);
                const auto rate_diff = wave->nSamplesPerSec > 44100 ? wave->nSamplesPerSec - 44100 : 44100 - wave->nSamplesPerSec;
                const auto bitrate = static_cast<unsigned long long>(wave->nAvgBytesPerSec) * 8;
                const auto bitrate_diff = bitrate > 128000 ? bitrate - 128000 : 128000 - bitrate;
                const auto score = static_cast<unsigned long long>(wave->nChannels == 2 ? 0 : 100000000) + static_cast<unsigned long long>(rate_diff) * 1000 + bitrate_diff;
                if (score < best) { chosen = candidate; best = score; }
            }
        }
        if (SUCCEEDED(hr) && !chosen) hr = HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
        wchar_t name[] = L"Audio";
        if (SUCCEEDED(hr)) hr = set_stream_identity(chosen.Get(), 2, name);
        if (SUCCEEDED(hr)) hr = profile->AddStream(chosen.Get());
    }
    // The runtime remains loaded because returned COM objects depend on its code.
    return SUCCEEDED(hr) ? profile.CopyTo(result) : hr;
}
}
