#include "still_branch.h"
#include "still_trigger.h"
#include <new>

namespace tycapture {
using Microsoft::WRL::ComPtr;
namespace {
constexpr GUID kNullRenderer = {0xc1f400a4, 0x3f08, 0x11d3, {0x9f, 0x0b, 0x00, 0x60, 0x08, 0x03, 0x9e, 0x37}};
}

StillBranch::~StillBranch() { reset(); }

HRESULT StillBranch::attach(IGraphBuilder* graph, ICaptureGraphBuilder2* builder, IBaseFilter* source, bool queue_events) {
    if (!graph || !builder || !source) return E_POINTER;
    if (grabber_) return VFW_E_WRONG_STATE;
    ComPtr<IPin> pin;
    HRESULT hr = builder->FindPin(source, PINDIR_OUTPUT, &PIN_CATEGORY_STILL, &MEDIATYPE_Video, FALSE, 0, &pin);
    if (hr == E_FAIL) return VFW_E_NOT_FOUND;
    ComPtr<IAMVideoControl> control;
    if (SUCCEEDED(hr)) hr = source->QueryInterface(IID_PPV_ARGS(&control));
    long capabilities = 0;
    if (SUCCEEDED(hr)) hr = control->GetCaps(pin.Get(), &capabilities);
    const long required = queue_events ? VideoControlFlag_ExternalTriggerEnable : VideoControlFlag_Trigger;
    if (SUCCEEDED(hr) && !(capabilities & required)) hr = HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED);
    ComPtr<IBaseFilter> filter, sink;
    ComPtr<SampleGrabber> grabber;
    ComPtr<FrameCallback> callback;
    if (SUCCEEDED(hr)) hr = CoCreateInstance(kSampleGrabberClass, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&filter));
    if (SUCCEEDED(hr)) hr = filter.As(&grabber);
    AM_MEDIA_TYPE requested{};
    requested.majortype = MEDIATYPE_Video; requested.subtype = MEDIASUBTYPE_RGB24; requested.formattype = FORMAT_VideoInfo;
    if (SUCCEEDED(hr)) hr = grabber->SetMediaType(&requested);
    if (SUCCEEDED(hr)) hr = grabber->SetBufferSamples(FALSE);
    if (SUCCEEDED(hr)) hr = graph->AddFilter(filter.Get(), L"Still sampler");
    if (SUCCEEDED(hr)) hr = CoCreateInstance(kNullRenderer, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&sink));
    if (SUCCEEDED(hr)) hr = graph->AddFilter(sink.Get(), L"Still sink");
    if (SUCCEEDED(hr)) { callback.Attach(new (std::nothrow) FrameCallback(queue_events)); if (!callback) hr = E_OUTOFMEMORY; }
    if (SUCCEEDED(hr)) hr = grabber->SetCallback(callback.Get(), 1);
    if (SUCCEEDED(hr)) hr = builder->RenderStream(&PIN_CATEGORY_STILL, &MEDIATYPE_Video, source, filter.Get(), sink.Get());
    if (FAILED(hr)) { if (grabber) grabber->SetCallback(nullptr, 1); return hr; }
    pin_ = pin; control_ = control; grabber_ = grabber; callback_ = callback; queue_events_ = queue_events;
    return S_OK;
}

HRESULT StillBranch::trigger() {
    if (!control_ || !pin_ || !callback_) return VFW_E_NOT_CONNECTED;
    if (queue_events_) return trigger_still(control_.Get(), pin_.Get());
    if (triggered_) return VFW_E_WRONG_STATE;
    triggered_ = true;
    callback_->clear();
    return trigger_still(control_.Get(), pin_.Get());
}

HRESULT StillBranch::copy(CapturedFrame& frame) const {
    if (!callback_) return VFW_E_NOT_CONNECTED;
    if (!triggered_) return VFW_E_WRONG_STATE;
    return callback_->copy(5000, frame);
}

HRESULT StillBranch::copy_event(std::uint64_t after_sequence, CapturedFrame& frame) const {
    if (!callback_) return VFW_E_NOT_CONNECTED;
    if (triggered_) return VFW_E_WRONG_STATE;
    return callback_->copy(5000, frame, after_sequence);
}

HRESULT StillBranch::pop_event(CapturedFrame& frame) {
    if (!callback_) return VFW_E_NOT_CONNECTED;
    if (triggered_) return VFW_E_WRONG_STATE;
    return callback_->pop_event(frame);
}

HRESULT StillBranch::enable_external() {
    if (!control_ || !pin_) return VFW_E_NOT_CONNECTED;
    if (!queue_events_ || external_changed_) return VFW_E_WRONG_STATE;
    return enable_external_still(control_.Get(), pin_.Get(), external_changed_, external_original_);
}

HRESULT StillBranch::restore_external() {
    if (!control_ || !pin_) return VFW_E_NOT_CONNECTED;
    const HRESULT hr = restore_external_still(control_.Get(), pin_.Get(), external_changed_, external_original_);
    if (SUCCEEDED(hr)) external_changed_ = false;
    return hr;
}

HRESULT StillBranch::media_type(AM_MEDIA_TYPE& type) const {
    if (!grabber_) return VFW_E_NOT_CONNECTED;
    return grabber_->GetConnectedMediaType(&type);
}

HRESULT StillBranch::complete() {
    if (!callback_) return VFW_E_NOT_CONNECTED;
    if (!triggered_) return VFW_E_WRONG_STATE;
    CapturedFrame frame;
    const HRESULT hr = callback_->copy(5000, frame);
    if (FAILED(hr)) return hr;
    callback_->clear();
    triggered_ = false;
    return S_OK;
}

void StillBranch::reset() {
    if (grabber_) grabber_->SetCallback(nullptr, 1);
    if (control_ && pin_ && external_changed_) restore_external();
    callback_.Reset(); grabber_.Reset(); pin_.Reset(); control_.Reset();
    triggered_ = false; queue_events_ = false; external_changed_ = false; external_original_ = 0;
}
}
