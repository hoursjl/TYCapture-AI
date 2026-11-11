#include "wmv_profile.h"
#include <dshow.h>
#include <dshowasf.h>
#include <wmsdk.h>
#include <wrl/client.h>
#include <cassert>
#include <cstdio>
#include <vector>

int main() {
    assert(SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)));
    {
        Microsoft::WRL::ComPtr<IWMProfile> profile;
        assert(tycapture::create_wmv9_profile(0, 480, 333333, false, &profile) == E_INVALIDARG);
        assert(SUCCEEDED(tycapture::create_wmv9_profile(640, 480, 333333, false, &profile)));
        DWORD count = 0;
        assert(SUCCEEDED(profile->GetStreamCount(&count)) && count == 1);
        Microsoft::WRL::ComPtr<IWMStreamConfig> stream;
        assert(SUCCEEDED(profile->GetStream(0, &stream)));
        Microsoft::WRL::ComPtr<IWMMediaProps> props;
        assert(SUCCEEDED(stream.As(&props)));
        // The real SDK profile must enable temporal compression for live video.
        Microsoft::WRL::ComPtr<IWMVideoMediaProps> video_options;
        assert(SUCCEEDED(stream.As(&video_options)));
        LONGLONG keyframe_interval = 0;
        assert(SUCCEEDED(video_options->GetMaxKeyFrameSpacing(&keyframe_interval)));
        assert(keyframe_interval == 30000000LL);
        DWORD bytes = 0; assert(SUCCEEDED(props->GetMediaType(nullptr, &bytes)) && bytes >= sizeof(WM_MEDIA_TYPE));
        std::vector<BYTE> buffer(bytes);
        auto* type = reinterpret_cast<WM_MEDIA_TYPE*>(buffer.data());
        assert(SUCCEEDED(props->GetMediaType(type, &bytes)) && type->subtype == WMMEDIASUBTYPE_WMV3);
        assert(type->cbFormat >= sizeof(WMVIDEOINFOHEADER));
        auto* video = reinterpret_cast<WMVIDEOINFOHEADER*>(type->pbFormat);
        assert(video->bmiHeader.biWidth == 640 && video->bmiHeader.biHeight == 480 && video->AvgTimePerFrame == 333333);
        Microsoft::WRL::ComPtr<IBaseFilter> writer;
        assert(SUCCEEDED(CoCreateInstance(CLSID_WMAsfWriter, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&writer))));
        Microsoft::WRL::ComPtr<IGraphBuilder> graph;
        assert(SUCCEEDED(CoCreateInstance(CLSID_FilterGraph, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&graph))));
        assert(SUCCEEDED(graph->AddFilter(writer.Get(), L"ASF writer")));
        Microsoft::WRL::ComPtr<IConfigAsfWriter> config;
        assert(SUCCEEDED(writer.As(&config)));
        const HRESULT configured = config->ConfigureFilterUsingProfile(profile.Get());
        std::printf("Configure video-only profile: 0x%08lX\n", static_cast<unsigned long>(configured));
        std::fflush(stdout);
        assert(SUCCEEDED(configured));
        profile.Reset();
        assert(SUCCEEDED(tycapture::create_wmv9_profile(640, 480, 333333, true, &profile)));
        assert(SUCCEEDED(profile->GetStreamCount(&count)) && count == 2);
        assert(SUCCEEDED(config->ConfigureFilterUsingProfile(profile.Get())));
    }
    CoUninitialize();
}
