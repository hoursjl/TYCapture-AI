#include "preview.h"
#include "hevc_bitrate.h"
#include "hevc_video_format.h"
#include "hevc_audio_format.h"
#include <mmreg.h>
#include <algorithm>
#include <new>

using Microsoft::WRL::ComPtr;

namespace tycapture {
namespace {
constexpr GUID kNullRenderer = {0xc1f400a4, 0x3f08, 0x11d3, {0x9f, 0x0b, 0x00, 0x60, 0x08, 0x03, 0x9e, 0x37}};

void clear_media_type(AM_MEDIA_TYPE& media) {
    CoTaskMemFree(media.pbFormat);
    if (media.pUnk) media.pUnk->Release();
}

HRESULT add_sampler(IGraphBuilder* graph, REFGUID major, REFGUID subtype, REFGUID format,
                    IBaseFilter** filter, SampleGrabber** grabber, IBaseFilter** sink) {
    HRESULT hr = CoCreateInstance(kSampleGrabberClass, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(filter));
    if (SUCCEEDED(hr)) hr = (*filter)->QueryInterface(IID_PPV_ARGS(grabber));
    AM_MEDIA_TYPE request{};
    request.majortype = major; request.subtype = subtype; request.formattype = format;
    if (SUCCEEDED(hr)) hr = (*grabber)->SetMediaType(&request);
    if (SUCCEEDED(hr)) hr = (*grabber)->SetBufferSamples(FALSE);
    if (SUCCEEDED(hr)) hr = graph->AddFilter(*filter, major == MEDIATYPE_Video ? L"HEVC video sampler" : L"HEVC audio sampler");
    if (SUCCEEDED(hr)) hr = CoCreateInstance(kNullRenderer, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(sink));
    if (SUCCEEDED(hr)) hr = graph->AddFilter(*sink, major == MEDIATYPE_Video ? L"HEVC video sink" : L"HEVC audio sink");
    return hr;
}
}

HRESULT Preview::recording_error() const {
    return hevc_recorder_ ? hevc_recorder_->status() : S_OK;
}

HRESULT Preview::finish_hevc_recording() {
    if (hevc_video_grabber_) hevc_video_grabber_->SetCallback(nullptr, 1);
    if (hevc_audio_grabber_) hevc_audio_grabber_->SetCallback(nullptr, 1);
    hevc_video_grabber_.Reset();
    hevc_audio_grabber_.Reset();
    hevc_video_callback_.Reset();
    hevc_audio_callback_.Reset();
    if (!hevc_recorder_) return S_OK;
    const HRESULT hr = hevc_recorder_->stop();
    hevc_recorder_.reset();
    return hr;
}

HRESULT Preview::start_hevc_recording(const std::wstring& path, IBaseFilter* audio, unsigned int hevc_mbps, bool still_during_recording, bool external_still) {
    const std::wstring previous_device = device_id_, previous_monitor = monitor_audio_id_;
    const HWND previous_parent = parent_;
    ComPtr<IBaseFilter> previous_source = source_;
    HRESULT hr = control_->Stop();
    ComPtr<ICaptureGraphBuilder2> builder;
    ComPtr<IBaseFilter> video_filter, video_sink, audio_filter, audio_sink;
    if (SUCCEEDED(hr)) hr = CoCreateInstance(CLSID_CaptureGraphBuilder2, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&builder));
    if (SUCCEEDED(hr)) hr = builder->SetFiltergraph(graph_.Get());
    if (SUCCEEDED(hr)) hr = add_sampler(graph_.Get(), MEDIATYPE_Video, MEDIASUBTYPE_RGB24, FORMAT_VideoInfo,
                                         &video_filter, &hevc_video_grabber_, &video_sink);
    if (SUCCEEDED(hr)) hr = builder->RenderStream(&PIN_CATEGORY_CAPTURE, &MEDIATYPE_Video, source_.Get(), video_filter.Get(), video_sink.Get());
    if (SUCCEEDED(hr) && audio && audio != source_.Get() && !monitor_tee_) hr = graph_->AddFilter(audio, L"HEVC audio source");
    if (SUCCEEDED(hr) && audio) hr = add_sampler(graph_.Get(), MEDIATYPE_Audio, MEDIASUBTYPE_PCM, FORMAT_WaveFormatEx,
                                                  &audio_filter, &hevc_audio_grabber_, &audio_sink);
    if (SUCCEEDED(hr) && audio) hr = monitor_tee_
        ? builder->RenderStream(nullptr, &MEDIATYPE_Audio, monitor_tee_.Get(), audio_filter.Get(), audio_sink.Get())
        : builder->RenderStream(&PIN_CATEGORY_CAPTURE, &MEDIATYPE_Audio, audio, audio_filter.Get(), audio_sink.Get());
    if (SUCCEEDED(hr) && still_during_recording) hr = attach_recording_still(builder.Get(), external_still);
    AM_MEDIA_TYPE video_type{}, audio_type{};
    HevcVideoFormat video_format{};
    std::int64_t interval = 0;
    if (SUCCEEDED(hr)) hr = hevc_video_grabber_->GetConnectedMediaType(&video_type);
    if (SUCCEEDED(hr) && video_type.formattype == FORMAT_VideoInfo && video_type.pbFormat && video_type.cbFormat >= sizeof(VIDEOINFOHEADER)) {
        const auto* info = reinterpret_cast<const VIDEOINFOHEADER*>(video_type.pbFormat);
        interval = info->AvgTimePerFrame;
        if (!describe_hevc_video(info->bmiHeader, video_format)) hr = E_INVALIDARG;
    } else if (SUCCEEDED(hr)) hr = E_INVALIDARG;
    if (interval <= 0) interval = 333333;
    PcmAudioFormat audio_format{};
    if (SUCCEEDED(hr) && audio) hr = hevc_audio_grabber_->GetConnectedMediaType(&audio_type);
    if (SUCCEEDED(hr) && audio && audio_type.formattype == FORMAT_WaveFormatEx) {
        if (!describe_hevc_audio(audio_type.pbFormat, audio_type.cbFormat, audio_format)) hr = E_INVALIDARG;
    } else if (SUCCEEDED(hr) && audio) hr = E_INVALIDARG;
    clear_media_type(video_type);
    clear_media_type(audio_type);
    if (SUCCEEDED(hr)) {
        hevc_recorder_.reset(new (std::nothrow) HevcRecorder());
        if (!hevc_recorder_) hr = E_OUTOFMEMORY;
    }
    if (SUCCEEDED(hr)) {
        unsigned int bitrate = 0;
        if (!resolve_hevc_bitrate(video_format.width, video_format.height, interval, hevc_mbps, bitrate)) hr = E_INVALIDARG;
        if (SUCCEEDED(hr)) hr = hevc_recorder_->start(path, video_format.width, video_format.height, interval, bitrate,
                                                       audio ? &audio_format : nullptr, video_format.bottom_up);
        if (FAILED(hr)) hevc_recorder_.reset();
    }
    if (SUCCEEDED(hr)) {
        hevc_video_callback_.Attach(new (std::nothrow) RecordingCallback(*hevc_recorder_, RecordingStream::Video));
        if (!hevc_video_callback_) hr = E_OUTOFMEMORY;
        else {
            hevc_video_callback_->configure_video_zoom(video_format.width, video_format.height, video_format.bottom_up, zoom_percent_, zoom_focus_x_, zoom_focus_y_);
            hevc_video_callback_->set_video_mirror(software_mirror_);
        }
    }
    if (SUCCEEDED(hr)) hr = hevc_video_grabber_->SetCallback(hevc_video_callback_.Get(), 1);
    if (SUCCEEDED(hr) && audio) {
        hevc_audio_callback_.Attach(new (std::nothrow) RecordingCallback(*hevc_recorder_, RecordingStream::Audio, &audio_format));
        if (!hevc_audio_callback_) hr = E_OUTOFMEMORY;
    }
    if (SUCCEEDED(hr) && audio) hr = hevc_audio_grabber_->SetCallback(hevc_audio_callback_.Get(), 1);
    if (SUCCEEDED(hr)) hr = control_->Run();
    if (SUCCEEDED(hr)) { recording_ = true; return S_OK; }

    // Release graph references before restoring the previous preview.
    builder.Reset(); video_filter.Reset(); video_sink.Reset(); audio_filter.Reset(); audio_sink.Reset();
    stop(true);
    if (FAILED(activate_source(previous_source, previous_device, previous_parent, previous_monitor)) && !previous_monitor.empty()) {
        stop(true);
        activate_source(previous_source, previous_device, previous_parent);
    }
    return hr;
}

}
