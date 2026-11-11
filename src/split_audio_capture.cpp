#include "split_audio_capture.h"
#include "split_audio_clock.h"
#include <cmath>
#include <limits>
#include <new>

using Microsoft::WRL::ComPtr;

namespace tycapture {
namespace {
constexpr GUID kNullRenderer = {0xc1f400a4, 0x3f08, 0x11d3, {0x9f, 0x0b, 0x00, 0x60, 0x08, 0x03, 0x9e, 0x37}};
HRESULT bind_audio(const std::wstring& id, IBaseFilter** result) {
    if (!result || id.empty()) return E_INVALIDARG;
    *result = nullptr;
    ComPtr<ICreateDevEnum> devices; ComPtr<IEnumMoniker> items; ComPtr<IMoniker> moniker;
    HRESULT hr = CoCreateInstance(CLSID_SystemDeviceEnum, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&devices));
    if (SUCCEEDED(hr)) hr = devices->CreateClassEnumerator(CLSID_AudioInputDeviceCategory, &items, 0);
    if (hr == S_FALSE) return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
    while (SUCCEEDED(hr) && items->Next(1, &moniker, nullptr) == S_OK) {
        LPOLESTR name = nullptr;
        hr = moniker->GetDisplayName(nullptr, nullptr, &name);
        const bool match = SUCCEEDED(hr) && name && id == name;
        CoTaskMemFree(name);
        if (match) return moniker->BindToObject(nullptr, nullptr, IID_PPV_ARGS(result));
        moniker.Reset();
    }
    return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
}

class AudioCallback final : public SampleGrabberCallback {
public:
    AudioCallback(SplitHevcRecording& recorder, std::uint64_t session, std::int64_t origin)
        : recorder_(recorder), session_(session), origin_(origin) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** object) override {
        if (!object) return E_POINTER; *object = nullptr;
        if (iid == IID_IUnknown || iid == __uuidof(SampleGrabberCallback)) { *object = static_cast<SampleGrabberCallback*>(this); AddRef(); return S_OK; }
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return static_cast<ULONG>(InterlockedIncrement(&references_)); }
    ULONG STDMETHODCALLTYPE Release() override { const long refs = InterlockedDecrement(&references_); if (!refs) delete this; return static_cast<ULONG>(refs); }
    HRESULT STDMETHODCALLTYPE SampleCB(double, IMediaSample*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE BufferCB(double time, BYTE* buffer, long length) override {
        const double limit = static_cast<double>((std::numeric_limits<std::int64_t>::max)()) / 10000000.0;
        if (!buffer || length <= 0 || !std::isfinite(time) || time < 0 || time >= limit) return S_OK;
        const auto timestamp = origin_ + static_cast<std::int64_t>(time * 10000000.0);
        recorder_.audio(session_, timestamp, buffer, static_cast<size_t>(length));
        return S_OK;
    }
private:
    volatile long references_ = 1;
    SplitHevcRecording& recorder_;
    std::uint64_t session_;
    std::int64_t origin_;
};
}

SplitAudioCapture::~SplitAudioCapture() { stop(); }

HRESULT SplitAudioCapture::prepare(const std::wstring& device_id) {
    stop();
    if (device_id.empty() || device_id == kVideoSourceAudioId) return E_INVALIDARG;
    ComPtr<IBaseFilter> source; HRESULT hr = bind_audio(device_id, &source);
    ComPtr<ICaptureGraphBuilder2> builder;
    if (SUCCEEDED(hr)) hr = CoCreateInstance(CLSID_FilterGraph, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&graph_));
    if (SUCCEEDED(hr)) hr = CoCreateInstance(CLSID_CaptureGraphBuilder2, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&builder));
    if (SUCCEEDED(hr)) hr = graph_.As(&control_);
    if (SUCCEEDED(hr)) hr = builder->SetFiltergraph(graph_.Get());
    if (SUCCEEDED(hr)) hr = graph_->AddFilter(source.Get(), L"Split audio source");
    if (SUCCEEDED(hr)) hr = CoCreateInstance(kSampleGrabberClass, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&grabber_filter_));
    if (SUCCEEDED(hr)) hr = grabber_filter_.As(&grabber_);
    AM_MEDIA_TYPE request{}; request.majortype = MEDIATYPE_Audio; request.subtype = MEDIASUBTYPE_PCM; request.formattype = FORMAT_WaveFormatEx;
    if (SUCCEEDED(hr)) hr = grabber_->SetMediaType(&request);
    if (SUCCEEDED(hr)) hr = grabber_->SetBufferSamples(FALSE);
    if (SUCCEEDED(hr)) hr = graph_->AddFilter(grabber_filter_.Get(), L"Split audio sampler");
    if (SUCCEEDED(hr)) hr = CoCreateInstance(kNullRenderer, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&sink_));
    if (SUCCEEDED(hr)) hr = graph_->AddFilter(sink_.Get(), L"Split audio sink");
    if (SUCCEEDED(hr)) hr = builder->RenderStream(&PIN_CATEGORY_CAPTURE, &MEDIATYPE_Audio, source.Get(), grabber_filter_.Get(), sink_.Get());
    AM_MEDIA_TYPE connected{};
    if (SUCCEEDED(hr)) hr = grabber_->GetConnectedMediaType(&connected);
    if (SUCCEEDED(hr) && (connected.formattype != FORMAT_WaveFormatEx || !describe_hevc_audio(connected.pbFormat, connected.cbFormat, format_))) hr = E_INVALIDARG;
    CoTaskMemFree(connected.pbFormat); if (connected.pUnk) connected.pUnk->Release();
    if (FAILED(hr)) { stop(); return hr; }
    return S_OK;
}

HRESULT SplitAudioCapture::start(SplitHevcRecording& recorder, std::uint64_t session, std::int64_t origin) {
    if (!graph_ || !control_ || !grabber_ || !session || origin < 0) return E_INVALIDARG;
    std::int64_t audio_origin = 0;
    if (!split_audio_graph_origin(origin, GetTickCount64(), audio_origin)) return E_INVALIDARG;
    callback_ = new (std::nothrow) AudioCallback(recorder, session, audio_origin);
    if (!callback_) return E_OUTOFMEMORY;
    HRESULT hr = grabber_->SetCallback(callback_, 1);
    if (SUCCEEDED(hr)) hr = control_->Run();
    if (FAILED(hr)) { grabber_->SetCallback(nullptr, 1); callback_->Release(); callback_ = nullptr; }
    return hr;
}

void SplitAudioCapture::stop() {
    if (grabber_) grabber_->SetCallback(nullptr, 1);
    if (control_) control_->Stop();
    if (callback_) { callback_->Release(); callback_ = nullptr; }
    sink_.Reset(); grabber_.Reset(); grabber_filter_.Reset(); control_.Reset(); graph_.Reset(); format_ = {};
}
}
