#include "preview.h"
#include <limits>
#include <new>

namespace tycapture {
using Microsoft::WRL::ComPtr;
namespace {
constexpr GUID kNullRenderer = {0xc1f400a4, 0x3f08, 0x11d3, {0x9f, 0x0b, 0x00, 0x60, 0x08, 0x03, 0x9e, 0x37}};
}

HRESULT Preview::prepare_still(std::uint64_t expected_session, bool external_events) {
    if (!running_) return VFW_E_NOT_CONNECTED;
    if (editing_stream_) return VFW_E_WRONG_STATE;
    if (session_id_ != expected_session) return HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);
    if (still_branch_) return still_branch_->event_mode() == external_events ? S_OK : VFW_E_WRONG_STATE;
    if (recording_) return VFW_E_WRONG_STATE;
    long capabilities = 0;
    HRESULT hr = get_still_capabilities(capabilities);
    if (FAILED(hr)) return hr;
    if (!(capabilities & (external_events ? VideoControlFlag_ExternalTriggerEnable : VideoControlFlag_Trigger))) return HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED);
    if (!running_ || session_id_ != expected_session) return HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);
    const auto source = source_;
    const auto device = device_id_;
    const auto monitor = monitor_audio_id_;
    const HWND parent = parent_;
    editing_stream_ = true;
    hr = control_->Stop();
    ComPtr<ICaptureGraphBuilder2> builder;
    ComPtr<IPin> capture, peer;
    ComPtr<IBaseFilter> sink;
    if (SUCCEEDED(hr)) hr = CoCreateInstance(CLSID_CaptureGraphBuilder2, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&builder));
    if (SUCCEEDED(hr)) hr = builder->SetFiltergraph(graph_.Get());
    if (SUCCEEDED(hr)) hr = builder->FindPin(source.Get(), PINDIR_OUTPUT, &PIN_CATEGORY_CAPTURE, &MEDIATYPE_Video, FALSE, 0, &capture);
    if (SUCCEEDED(hr)) {
        const HRESULT connected = capture->ConnectedTo(&peer);
        if (connected == VFW_E_NOT_CONNECTED) {
            hr = CoCreateInstance(kNullRenderer, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&sink));
            if (SUCCEEDED(hr)) hr = graph_->AddFilter(sink.Get(), L"Still capture support");
            if (SUCCEEDED(hr)) hr = builder->RenderStream(&PIN_CATEGORY_CAPTURE, &MEDIATYPE_Video, source.Get(), nullptr, sink.Get());
        } else if (FAILED(connected)) hr = connected;
    }
    std::shared_ptr<StillBranch> branch;
    if (SUCCEEDED(hr)) { try { branch = std::make_shared<StillBranch>(); } catch (const std::bad_alloc&) { hr = E_OUTOFMEMORY; } }
    if (SUCCEEDED(hr)) hr = branch->attach(graph_.Get(), builder.Get(), source.Get(), external_events);
    if (SUCCEEDED(hr) && external_events) hr = branch->enable_external();
    if (SUCCEEDED(hr)) hr = control_->Run();
    if (SUCCEEDED(hr)) {
        still_branch_ = std::move(branch);
        if (callback_) callback_->clear();
        if (++session_counter_ == 0) ++session_counter_;
        session_id_ = session_counter_;
    } else {
        if (control_) control_->Stop();
        branch.reset();
        stop();
        if (FAILED(activate_source(source, device, parent, monitor)) && !monitor.empty()) {
            stop();
            activate_source(source, device, parent);
        }
    }
    editing_stream_ = false;
    return hr;
}

HRESULT Preview::trigger_still(std::uint64_t expected_session) {
    if (!running_) return VFW_E_NOT_CONNECTED;
    if (editing_stream_) return VFW_E_WRONG_STATE;
    if (session_id_ != expected_session) return HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);
    const auto branch = still_branch_;
    if (!branch) return VFW_E_NOT_CONNECTED;
    editing_stream_ = true;
    const HRESULT hr = branch->trigger();
    editing_stream_ = false;
    return running_ && session_id_ == expected_session && still_branch_ == branch ? hr : HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);
}

HRESULT Preview::get_still_frame(VideoFrame& result, std::uint64_t expected_session) const {
    return get_still_sample(result, expected_session, false, 0);
}

HRESULT Preview::get_still_event(VideoFrame& result, std::uint64_t expected_session, std::uint64_t after_sequence) const {
    return get_still_sample(result, expected_session, true, after_sequence);
}

HRESULT Preview::get_still_sample(VideoFrame& result, std::uint64_t expected_session, bool event, std::uint64_t after_sequence) const {
    if (!running_) return VFW_E_NOT_CONNECTED;
    if (session_id_ != expected_session) return HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);
    const auto branch = still_branch_;
    if (!branch) return VFW_E_NOT_CONNECTED;
    AM_MEDIA_TYPE type{};
    HRESULT hr = branch->media_type(type);
    VideoFrame frame{};
    if (SUCCEEDED(hr) && type.pbFormat && type.formattype == FORMAT_VideoInfo && type.cbFormat >= sizeof(VIDEOINFOHEADER) && type.subtype == MEDIASUBTYPE_RGB24) {
        const auto& bitmap = reinterpret_cast<const VIDEOINFOHEADER*>(type.pbFormat)->bmiHeader;
        if (bitmap.biWidth > 0 && bitmap.biHeight && bitmap.biHeight != (std::numeric_limits<LONG>::min)() && bitmap.biBitCount == 24 && bitmap.biCompression == BI_RGB) {
            const auto stride = (static_cast<long long>(bitmap.biWidth) * 3 + 3) & ~3LL;
            const auto height = bitmap.biHeight < 0 ? -static_cast<long long>(bitmap.biHeight) : bitmap.biHeight;
            if (stride <= (std::numeric_limits<long>::max)() && stride * height <= 256LL * 1024 * 1024) {
                frame.width = bitmap.biWidth; frame.height = static_cast<long>(height);
                frame.stride = static_cast<long>(stride); frame.bottom_up = bitmap.biHeight > 0;
            }
        }
    }
    CoTaskMemFree(type.pbFormat); if (type.pUnk) type.pUnk->Release();
    if (FAILED(hr)) return hr;
    if (!frame.width) return VFW_E_INVALIDMEDIATYPE;
    CapturedFrame captured;
    hr = event ? branch->pop_event(captured) : branch->copy(captured);
    if (FAILED(hr)) return hr;
    if (event && captured.sequence <= after_sequence) return HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);
    if (session_id_ != expected_session || !running_ || still_branch_ != branch) return HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);
    if (captured.pixels.size() < static_cast<std::size_t>(frame.stride) * frame.height) return VFW_E_BUFFER_UNDERFLOW;
    frame.sequence = captured.sequence; frame.received_tick = captured.received_tick; frame.received_utc = captured.received_utc;
    frame.pixels = std::move(captured.pixels); result = std::move(frame);
    return S_OK;
}

HRESULT Preview::close_still(std::uint64_t expected_session, bool completed) {
    if (!running_) return VFW_E_NOT_CONNECTED;
    if (editing_stream_) return VFW_E_WRONG_STATE;
    if (session_id_ != expected_session) return HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);
    if (!still_branch_) return S_OK;
    if (recording_) return completed ? still_branch_->complete() : S_OK;
    const auto source = source_; const auto device = device_id_; const auto monitor = monitor_audio_id_; const HWND parent = parent_;
    editing_stream_ = true;
    HRESULT restored = S_OK;
    if (still_branch_->event_mode()) {
        restored = control_->Stop();
        if (SUCCEEDED(restored)) restored = still_branch_->restore_external();
    }
    stop();
    HRESULT hr = activate_source(source, device, parent, monitor);
    if (FAILED(hr) && !monitor.empty()) { stop(); activate_source(source, device, parent); }
    editing_stream_ = false;
    return FAILED(restored) ? restored : hr;
}

HRESULT Preview::attach_recording_still(ICaptureGraphBuilder2* builder, bool external_still) {
    if (!builder || !graph_ || !source_) return E_POINTER;
    std::shared_ptr<StillBranch> branch;
    try { branch = std::make_shared<StillBranch>(); } catch (const std::bad_alloc&) { return E_OUTOFMEMORY; }
    HRESULT hr = branch->attach(graph_.Get(), builder, source_.Get(), external_still);
    if (SUCCEEDED(hr) && external_still) hr = branch->enable_external();
    if (SUCCEEDED(hr)) still_branch_ = std::move(branch);
    return hr;
}
}
