#include "preview.h"
#include "camera_control_settings.h"
#include "agent_dispatch.h"
#include "video_layout.h"
#include "wmv_profile.h"
#include "video_flip.h"
#include "frame_zoom.h"
#include "frame_mirror.h"
#include <dshowasf.h>
#include <olectl.h>
#include <dvdmedia.h>
#include <commctrl.h>
#include <windowsx.h>
#include <algorithm>
#include <limits>
#include <new>

using Microsoft::WRL::ComPtr;

namespace tycapture {

namespace {
// Video Renderer input may originate on its own thread. Forward via a UI-thread drain.
LRESULT CALLBACK video_input_drain_proc(HWND hwnd, UINT message, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR data) {
    if (message == WM_NCDESTROY) {
        RemoveWindowSubclass(hwnd, video_input_drain_proc, 1);
        return DefSubclassProc(hwnd, message, wp, lp);
    }
    const HWND parent = reinterpret_cast<HWND>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    auto* preview = reinterpret_cast<Preview*>(data);
    switch (message) {
    case WM_MOUSEMOVE: case WM_LBUTTONDOWN: case WM_LBUTTONUP: case WM_LBUTTONDBLCLK:
    case WM_RBUTTONDOWN: case WM_RBUTTONUP: case WM_RBUTTONDBLCLK:
    case WM_MBUTTONDOWN: case WM_MBUTTONUP: case WM_MBUTTONDBLCLK: {
        RECT client{};
        if (!parent || !preview || !GetClientRect(parent, &client)) return 0;
        const RECT video = preview->display_rect(client.right, client.bottom);
        POINT point{GET_X_LPARAM(lp) + video.left, GET_Y_LPARAM(lp) + video.top};
        if (message == WM_RBUTTONUP) {
            ClientToScreen(parent, &point);
            PostMessageW(parent, WM_CONTEXTMENU, reinterpret_cast<WPARAM>(parent), MAKELPARAM(point.x, point.y));
        } else PostMessageW(parent, message, wp, MAKELPARAM(point.x, point.y));
        return 0;
    }
    case WM_MOUSEWHEEL: case WM_KEYDOWN: case WM_KEYUP: case WM_CHAR:
    case WM_DEADCHAR: case WM_SYSKEYDOWN: case WM_SYSKEYUP: case WM_SYSCHAR: case WM_SYSDEADCHAR:
        if (parent) PostMessageW(parent, message, wp, lp);
        return 0;
    }
    return DefSubclassProc(hwnd, message, wp, lp);
}

LRESULT CALLBACK windowless_host_proc(HWND hwnd, UINT message, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR data) {
    auto* renderer = reinterpret_cast<WindowlessRenderer*>(data);
    if (message == WM_PAINT) {
        PAINTSTRUCT paint{};
        HDC dc = BeginPaint(hwnd, &paint);
        if (renderer && renderer->control()) renderer->control()->RepaintVideo(hwnd, dc);
        EndPaint(hwnd, &paint);
        return 0;
    }
    if (message == WM_ERASEBKGND) return 1;
    if (message == WM_DISPLAYCHANGE && renderer && renderer->control()) renderer->control()->DisplayModeChanged();
    return DefSubclassProc(hwnd, message, wp, lp);
}

struct MediaTypeOwner {
    AM_MEDIA_TYPE* value = nullptr;
    ~MediaTypeOwner() {
        if (value) {
            CoTaskMemFree(value->pbFormat);
            if (value->pUnk) value->pUnk->Release();
            CoTaskMemFree(value);
        }
    }
};

bool describe_format(const AM_MEDIA_TYPE& type, int index, StreamFormat& result) {
    const BITMAPINFOHEADER* bitmap = nullptr;
    REFERENCE_TIME interval = 0;
    if (type.majortype != MEDIATYPE_Video || !type.pbFormat) return false;
    if (type.formattype == FORMAT_VideoInfo && type.cbFormat >= sizeof(VIDEOINFOHEADER)) {
        const auto* info = reinterpret_cast<const VIDEOINFOHEADER*>(type.pbFormat);
        bitmap = &info->bmiHeader;
        interval = info->AvgTimePerFrame;
    } else if (type.formattype == FORMAT_VideoInfo2 && type.cbFormat >= sizeof(VIDEOINFOHEADER2)) {
        const auto* info = reinterpret_cast<const VIDEOINFOHEADER2*>(type.pbFormat);
        bitmap = &info->bmiHeader;
        interval = info->AvgTimePerFrame;
    }
    if (!bitmap || bitmap->biWidth <= 0 || bitmap->biHeight == 0 || bitmap->biHeight == (std::numeric_limits<LONG>::min)()) return false;
    result = {index, type.subtype, bitmap->biWidth, bitmap->biHeight < 0 ? -bitmap->biHeight : bitmap->biHeight, interval};
    return true;
}
}

static HRESULT bind_category_device(REFCLSID category, const std::wstring& id, ComPtr<IBaseFilter>& source) {
    ComPtr<ICreateDevEnum> devices;
    ComPtr<IEnumMoniker> enumerator;
    HRESULT hr = CoCreateInstance(CLSID_SystemDeviceEnum, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&devices));
    if (SUCCEEDED(hr)) hr = devices->CreateClassEnumerator(category, &enumerator, 0);
    if (hr == S_FALSE) return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
    if (FAILED(hr)) return hr;
    ComPtr<IMoniker> moniker;
    while (enumerator->Next(1, &moniker, nullptr) == S_OK) {
        LPOLESTR name = nullptr;
        hr = moniker->GetDisplayName(nullptr, nullptr, &name);
        const bool match = SUCCEEDED(hr) && name && id == name;
        CoTaskMemFree(name);
        if (match) return moniker->BindToObject(nullptr, nullptr, IID_PPV_ARGS(&source));
        moniker.Reset();
    }
    return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
}

Preview::~Preview() { stop(); clear_compressor(); clear_audio(); clear_audio_compressor(); }

HRESULT Preview::set_windowless_preview(bool enabled) {
    if (running_ || editing_stream_) return VFW_E_WRONG_STATE;
    windowless_requested_ = enabled;
    if (!enabled) crosshair_enabled_ = false;
    return S_OK;
}

HRESULT Preview::set_crosshair(bool enabled) {
    if (!running_ && windowless_requested_) { crosshair_enabled_ = enabled; return S_OK; }
    if (!running_ || !windowless_renderer_.control()) return VFW_E_NOT_CONNECTED;
    const HRESULT hr = picture_overlay() ? windowless_renderer_.set_picture_overlay(picture_overlay(), picture_opacity_, enabled)
                                         : windowless_renderer_.set_crosshair(enabled);
    if (SUCCEEDED(hr)) {
        crosshair_enabled_ = enabled;
        if (parent_) InvalidateRect(parent_, nullptr, TRUE);
    }
    return hr;
}

HRESULT Preview::set_picture_overlay(OverlayImage image) {
    if (!windowless_requested_) return VFW_E_WRONG_STATE;
    if (!image.width || !image.height || image.width > 8192 || image.height > 8192 ||
        static_cast<unsigned long long>(image.width) * image.height * 4 != image.bgra.size() || image.bgra.size() > 64ULL * 1024 * 1024) return E_INVALIDARG;
    HRESULT hr = running_ ? windowless_renderer_.set_picture_overlay(&image, picture_opacity_, crosshair_enabled_) : S_OK;
    if (SUCCEEDED(hr)) {
        picture_overlay_ = std::move(image);
        if (parent_) InvalidateRect(parent_, nullptr, TRUE);
    }
    return hr;
}

HRESULT Preview::clear_picture_overlay() {
    if (!picture_overlay()) return S_FALSE;
    const HRESULT hr = running_ && windowless_renderer_.control()
        ? windowless_renderer_.set_picture_overlay(nullptr, picture_opacity_, crosshair_enabled_) : S_OK;
    if (SUCCEEDED(hr)) {
        picture_overlay_ = {};
        if (parent_) InvalidateRect(parent_, nullptr, TRUE);
    }
    return hr;
}

HRESULT Preview::set_picture_opacity(unsigned char opacity) {
    const HRESULT hr = running_ && picture_overlay() && windowless_renderer_.control()
        ? windowless_renderer_.set_picture_overlay(picture_overlay(), opacity, crosshair_enabled_) : S_OK;
    if (SUCCEEDED(hr)) {
        picture_opacity_ = opacity;
        if (parent_) InvalidateRect(parent_, nullptr, TRUE);
    }
    return hr;
}

HRESULT Preview::prepare_audio_compressor(const std::wstring& id, IBaseFilter** result) {
    if (!result) return E_POINTER;
    *result = nullptr;
    if (id.empty()) return E_INVALIDARG;
    if (recording_ || editing_stream_) return VFW_E_WRONG_STATE;
    if (!configured_audio_compressor_ || configured_audio_compressor_id_ != id) {
        ComPtr<IBaseFilter> candidate;
        const HRESULT hr = bind_category_device(CLSID_AudioCompressorCategory, id, candidate);
        if (FAILED(hr)) return hr;
        configured_audio_compressor_ = candidate;
        configured_audio_compressor_id_ = id;
    }
    return configured_audio_compressor_.CopyTo(result);
}

void Preview::clear_audio_compressor() {
    if (recording_ || editing_stream_) return;
    configured_audio_compressor_.Reset();
    configured_audio_compressor_id_.clear();
}

HRESULT Preview::show_audio_compressor_properties(const std::wstring& id, HWND parent) {
    ComPtr<IBaseFilter> compressor;
    HRESULT hr = prepare_audio_compressor(id, &compressor);
    if (FAILED(hr)) return hr;
    ComPtr<ISpecifyPropertyPages> pages;
    ComPtr<IUnknown> object;
    if (SUCCEEDED(compressor.As(&pages))) object = compressor;
    else {
        ComPtr<IEnumPins> pins;
        hr = compressor->EnumPins(&pins);
        if (FAILED(hr)) return hr;
        ComPtr<IPin> pin;
        while (pins->Next(1, &pin, nullptr) == S_OK) {
            PIN_DIRECTION direction{};
            if (SUCCEEDED(pin->QueryDirection(&direction)) && direction == PINDIR_OUTPUT && SUCCEEDED(pin.As(&pages))) {
                object = pin;
                break;
            }
            pin.Reset();
        }
    }
    if (!pages || !object) return E_NOTIMPL;
    CAUUID ids{};
    hr = pages->GetPages(&ids);
    if (SUCCEEDED(hr) && ids.cElems && ids.pElems) {
        IUnknown* raw = object.Get();
        editing_stream_ = true;
        hr = OleCreatePropertyFrame(parent, 0, 0, L"Audio Codec Properties", 1, &raw, ids.cElems, ids.pElems, 0, 0, nullptr);
        editing_stream_ = false;
    } else if (SUCCEEDED(hr)) hr = E_NOTIMPL;
    CoTaskMemFree(ids.pElems);
    return hr;
}

HRESULT Preview::prepare_audio(const std::wstring& id, IBaseFilter** result) {
    if (!result) return E_POINTER;
    *result = nullptr;
    if (id.empty()) return E_INVALIDARG;
    if (recording_ || editing_stream_) return VFW_E_WRONG_STATE;
    if (id == kVideoSourceAudioId) {
        if (!running_ || !source_ || !graph_) return VFW_E_NOT_CONNECTED;
        ComPtr<ICaptureGraphBuilder2> builder;
        ComPtr<IPin> pin;
        HRESULT hr = CoCreateInstance(CLSID_CaptureGraphBuilder2, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&builder));
        if (SUCCEEDED(hr)) hr = builder->SetFiltergraph(graph_.Get());
        if (SUCCEEDED(hr)) hr = builder->FindPin(source_.Get(), PINDIR_OUTPUT, &PIN_CATEGORY_CAPTURE, &MEDIATYPE_Audio, FALSE, 0, &pin);
        if (hr == E_FAIL) return VFW_E_NOT_FOUND;
        if (FAILED(hr)) return hr;
        return source_.CopyTo(result);
    }
    if (!configured_audio_ || configured_audio_id_ != id) {
        ComPtr<IBaseFilter> candidate;
        const HRESULT hr = bind_category_device(CLSID_AudioInputDeviceCategory, id, candidate);
        if (FAILED(hr)) return hr;
        configured_audio_ = candidate;
        configured_audio_id_ = id;
    }
    return configured_audio_.CopyTo(result);
}

void Preview::clear_audio() {
    if (recording_ || editing_stream_ || audio_monitoring()) return;
    configured_audio_.Reset();
    configured_audio_id_.clear();
}

HRESULT Preview::get_audio_inputs(const std::wstring& id, std::vector<AudioInput>& inputs) {
    if (!running_) return VFW_E_NOT_CONNECTED;
    if (recording_ || editing_stream_) return VFW_E_WRONG_STATE;
    if (audio_monitoring() && id != monitor_audio_id_) return VFW_E_WRONG_STATE;
    const auto session = session_id_;
    ComPtr<IBaseFilter> audio;
    HRESULT hr = prepare_audio(id, &audio);
    if (FAILED(hr)) return hr;
    std::vector<AudioInput> found;
    hr = list_audio_inputs(audio.Get(), found);
    const bool same_source = id == kVideoSourceAudioId ? source_.Get() == audio.Get() : configured_audio_.Get() == audio.Get() && configured_audio_id_ == id;
    if (!running_ || session_id_ != session || !same_source) return HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);
    if (SUCCEEDED(hr)) inputs = std::move(found);
    return hr;
}

HRESULT Preview::set_audio_input_enabled(const std::wstring& id, const std::wstring& pin_id, bool expected, bool enabled, std::uint64_t expected_session) {
    if (!running_) return VFW_E_NOT_CONNECTED;
    if (recording_ || editing_stream_ || still_branch_) return VFW_E_WRONG_STATE;
    if (session_id_ != expected_session) return HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);
    if (audio_monitoring() && id != monitor_audio_id_) return VFW_E_WRONG_STATE;
    ComPtr<IBaseFilter> audio;
    HRESULT hr = prepare_audio(id, &audio);
    if (FAILED(hr)) return hr;
    bool attempted = false;
    editing_stream_ = true;
    struct ResetFlag { bool& flag; ~ResetFlag() { flag = false; } } reset{editing_stream_};
    hr = tycapture::set_audio_input(audio.Get(), pin_id, expected, enabled, attempted, [&] {
        const bool same_source = id == kVideoSourceAudioId ? source_.Get() == audio.Get() : configured_audio_.Get() == audio.Get() && configured_audio_id_ == id;
        return running_ && session_id_ == expected_session && !recording_ && same_source;
    });
    const bool same_source = id == kVideoSourceAudioId ? source_.Get() == audio.Get() : configured_audio_.Get() == audio.Get() && configured_audio_id_ == id;
    if (!running_ || session_id_ != expected_session || !same_source) return HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);
    if (attempted) {
        if (callback_) callback_->clear();
        if (++session_counter_ == 0) ++session_counter_;
        session_id_ = session_counter_;
    }
    return hr;
}

HRESULT Preview::show_audio_properties(const std::wstring& id, bool capture_pin, HWND parent) {
    if (audio_monitoring()) return VFW_E_WRONG_STATE;
    ComPtr<IBaseFilter> audio;
    HRESULT hr = prepare_audio(id, &audio);
    if (FAILED(hr)) return hr;
    ComPtr<IGraphBuilder> graph;
    ComPtr<ICaptureGraphBuilder2> builder;
    ComPtr<ISpecifyPropertyPages> pages;
    if (capture_pin) {
        if (id == kVideoSourceAudioId) graph = graph_;
        else hr = CoCreateInstance(CLSID_FilterGraph, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&graph));
        if (SUCCEEDED(hr)) hr = CoCreateInstance(CLSID_CaptureGraphBuilder2, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&builder));
        if (SUCCEEDED(hr)) hr = builder->SetFiltergraph(graph.Get());
        if (SUCCEEDED(hr) && id != kVideoSourceAudioId) hr = graph->AddFilter(audio.Get(), L"Audio source");
        if (SUCCEEDED(hr)) hr = builder->FindInterface(&PIN_CATEGORY_CAPTURE, &MEDIATYPE_Audio, audio.Get(), IID_PPV_ARGS(&pages));
    } else hr = audio.As(&pages);
    if (SUCCEEDED(hr)) {
        CAUUID ids{};
        hr = pages->GetPages(&ids);
        if (SUCCEEDED(hr) && ids.cElems && ids.pElems) {
            IUnknown* object = capture_pin ? static_cast<IUnknown*>(pages.Get()) : static_cast<IUnknown*>(audio.Get());
            editing_stream_ = true;
            hr = OleCreatePropertyFrame(parent, 0, 0, capture_pin ? L"Audio Capture Format" : L"Audio Device Properties", 1, &object,
                                        ids.cElems, ids.pElems, 0, 0, nullptr);
            editing_stream_ = false;
        } else if (SUCCEEDED(hr)) hr = E_NOTIMPL;
        CoTaskMemFree(ids.pElems);
    }
    pages.Reset();
    builder.Reset();
    if (graph && id != kVideoSourceAudioId) graph->RemoveFilter(audio.Get());
    return hr;
}

HRESULT Preview::prepare_compressor(const std::wstring& id, IBaseFilter** result) {
    if (!result) return E_POINTER;
    *result = nullptr;
    if (id.empty()) return E_INVALIDARG;
    if (recording_) return VFW_E_WRONG_STATE;
    if (!configured_compressor_ || configured_compressor_id_ != id) {
        ComPtr<IBaseFilter> candidate;
        const HRESULT hr = bind_category_device(CLSID_VideoCompressorCategory, id, candidate);
        if (FAILED(hr)) return hr;
        configured_compressor_ = candidate;
        configured_compressor_id_ = id;
    }
    return configured_compressor_.CopyTo(result);
}

void Preview::clear_compressor() {
    if (recording_) return;
    configured_compressor_.Reset();
    configured_compressor_id_.clear();
}

HRESULT Preview::show_compressor_properties(const std::wstring& id, HWND parent) {
    ComPtr<IBaseFilter> compressor;
    HRESULT hr = prepare_compressor(id, &compressor);
    if (FAILED(hr)) return hr;
    ComPtr<ISpecifyPropertyPages> pages;
    hr = compressor.As(&pages);
    if (SUCCEEDED(hr)) {
        CAUUID ids{};
        hr = pages->GetPages(&ids);
        if (SUCCEEDED(hr) && ids.cElems) {
            IUnknown* object = compressor.Get();
            hr = OleCreatePropertyFrame(parent, 0, 0, L"Video Codec Properties", 1, &object,
                                        ids.cElems, ids.pElems, 0, 0, nullptr);
            CoTaskMemFree(ids.pElems);
            return hr;
        }
        CoTaskMemFree(ids.pElems);
    }
    ComPtr<IAMVfwCompressDialogs> dialogs;
    if (SUCCEEDED(compressor.As(&dialogs)) && dialogs->ShowDialog(VfwCompressDialog_QueryConfig, nullptr) == S_OK)
        return dialogs->ShowDialog(VfwCompressDialog_Config, parent);
    return E_NOTIMPL;
}

HRESULT Preview::start(const std::wstring& device_id, HWND parent) {
    if (device_id.empty() || !IsWindow(parent)) return E_INVALIDARG;
    if (editing_stream_) return VFW_E_WRONG_STATE;
    stop();
    ComPtr<ICreateDevEnum> devices;
    ComPtr<IEnumMoniker> enumerator;
    ComPtr<IMoniker> moniker;
    ComPtr<IBaseFilter> source;
    HRESULT hr = CoCreateInstance(CLSID_SystemDeviceEnum, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_PPV_ARGS(&devices));
    if (SUCCEEDED(hr)) hr = devices->CreateClassEnumerator(CLSID_VideoInputDeviceCategory, &enumerator, 0);
    if (hr == S_FALSE) return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
    if (FAILED(hr)) return hr;
    while (enumerator->Next(1, &moniker, nullptr) == S_OK) {
        LPOLESTR name = nullptr;
        hr = moniker->GetDisplayName(nullptr, nullptr, &name);
        const bool match = SUCCEEDED(hr) && name && device_id == name;
        CoTaskMemFree(name);
        if (match) {
            hr = moniker->BindToObject(nullptr, nullptr, IID_PPV_ARGS(&source));
            if (FAILED(hr)) return hr;
            break;
        }
        moniker.Reset();
    }
    if (!source) return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
    hr = activate_source(source, device_id, parent);
    control_restore_failed_ = false;
    control_memory_status_ = S_OK;
    if (SUCCEEDED(hr) && control_memory_enabled_) {
        control_memory_status_ = restore_remembered_controls();
        control_restore_failed_ = FAILED(control_memory_status_);
    }
    return hr;
}

HRESULT Preview::activate_source(ComPtr<IBaseFilter> source, const std::wstring& device_id, HWND parent, const std::wstring& monitor_id) {
    ComPtr<ICaptureGraphBuilder2> builder;
    HRESULT hr = CoCreateInstance(CLSID_FilterGraph, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&graph_));
    if (SUCCEEDED(hr)) hr = CoCreateInstance(CLSID_CaptureGraphBuilder2, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&builder));
    if (SUCCEEDED(hr)) hr = builder->SetFiltergraph(graph_.Get());
    if (SUCCEEDED(hr)) hr = graph_->AddFilter(source.Get(), L"Video source");
    if (SUCCEEDED(hr) && windowless_requested_) {
        windowless_host_ = CreateWindowW(L"STATIC", L"", WS_CHILD | WS_CLIPSIBLINGS, 0, 0, 1, 1, parent, nullptr, GetModuleHandleW(nullptr), nullptr);
        if (!windowless_host_) hr = HRESULT_FROM_WIN32(GetLastError());
        if (SUCCEEDED(hr) && !SetWindowSubclass(windowless_host_, windowless_host_proc, 1, reinterpret_cast<DWORD_PTR>(&windowless_renderer_))) hr = E_FAIL;
        if (SUCCEEDED(hr)) hr = windowless_renderer_.initialize(graph_.Get(), windowless_host_);
    }
    ComPtr<IBaseFilter> grabber_filter;
    if (SUCCEEDED(hr)) {
        HRESULT sample_hr = CoCreateInstance(kSampleGrabberClass, nullptr, CLSCTX_INPROC_SERVER,
                                             IID_PPV_ARGS(&grabber_filter));
        if (SUCCEEDED(sample_hr)) sample_hr = grabber_filter.As(&grabber_);
        AM_MEDIA_TYPE requested{};
        requested.majortype = MEDIATYPE_Video;
        requested.subtype = MEDIASUBTYPE_RGB24;
        requested.formattype = FORMAT_VideoInfo;
        if (SUCCEEDED(sample_hr)) sample_hr = grabber_->SetMediaType(&requested);
        if (SUCCEEDED(sample_hr)) sample_hr = grabber_->SetBufferSamples(FALSE);
        if (SUCCEEDED(sample_hr)) {
            callback_.Attach(new (std::nothrow) FrameCallback());
            if (!callback_) sample_hr = E_OUTOFMEMORY;
        }
        if (SUCCEEDED(sample_hr)) sample_hr = grabber_->SetCallback(callback_.Get(), 1);
        if (SUCCEEDED(sample_hr)) sample_hr = graph_->AddFilter(grabber_filter.Get(), L"Frame sampler");
        if (SUCCEEDED(sample_hr)) sample_hr = builder->RenderStream(&PIN_CATEGORY_PREVIEW, &MEDIATYPE_Video, source.Get(), grabber_filter.Get(), windowless_renderer_.filter());
        if (FAILED(sample_hr)) {
            if (windowless_requested_) { stop(); return sample_hr; }
            // Rebuild the graph because a failed render may leave partial connections.
            if (grabber_) grabber_->SetCallback(nullptr, 1);
            grabber_.Reset();
            callback_.Reset();
            builder.Reset();
            graph_.Reset();
            hr = CoCreateInstance(CLSID_FilterGraph, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&graph_));
            if (SUCCEEDED(hr)) hr = CoCreateInstance(CLSID_CaptureGraphBuilder2, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&builder));
            if (SUCCEEDED(hr)) hr = builder->SetFiltergraph(graph_.Get());
            if (SUCCEEDED(hr)) hr = graph_->AddFilter(source.Get(), L"Video source");
            if (SUCCEEDED(hr)) hr = builder->RenderStream(&PIN_CATEGORY_PREVIEW, &MEDIATYPE_Video, source.Get(), nullptr, nullptr);
        }
    }
    if (SUCCEEDED(hr) && !monitor_id.empty()) {
        const bool video_audio = monitor_id == kVideoSourceAudioId;
        if (!video_audio && (!configured_audio_ || configured_audio_id_ != monitor_id)) {
            ComPtr<IBaseFilter> candidate;
            hr = bind_category_device(CLSID_AudioInputDeviceCategory, monitor_id, candidate);
            if (SUCCEEDED(hr)) { configured_audio_ = candidate; configured_audio_id_ = monitor_id; }
        }
        IBaseFilter* monitor_source = video_audio ? source.Get() : configured_audio_.Get();
        if (SUCCEEDED(hr) && !video_audio) hr = graph_->AddFilter(monitor_source, L"Monitor audio source");
        if (SUCCEEDED(hr)) hr = CoCreateInstance(CLSID_InfTee, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&monitor_tee_));
        if (SUCCEEDED(hr)) hr = graph_->AddFilter(monitor_tee_.Get(), L"Audio tee");
        if (SUCCEEDED(hr)) hr = builder->RenderStream(&PIN_CATEGORY_CAPTURE, &MEDIATYPE_Audio, monitor_source, nullptr, monitor_tee_.Get());
        if (SUCCEEDED(hr)) hr = CoCreateInstance(CLSID_DSoundRender, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&monitor_renderer_));
        if (SUCCEEDED(hr)) hr = graph_->AddFilter(monitor_renderer_.Get(), L"Monitor audio renderer");
        if (SUCCEEDED(hr)) hr = builder->RenderStream(nullptr, &MEDIATYPE_Audio, monitor_tee_.Get(), nullptr, monitor_renderer_.Get());
        ComPtr<IBasicAudio> volume;
        if (SUCCEEDED(hr)) hr = monitor_renderer_.As(&volume);
        if (SUCCEEDED(hr)) hr = volume->put_Volume(monitor_volume_);
    }
    if (SUCCEEDED(hr) && !windowless_requested_) hr = graph_.As(&window_);
    if (SUCCEEDED(hr)) hr = graph_.As(&control_);
    if (SUCCEEDED(hr) && window_) hr = window_->put_Owner(reinterpret_cast<OAHWND>(parent));
    if (SUCCEEDED(hr) && window_) hr = window_->put_WindowStyle(WS_CHILD | WS_CLIPSIBLINGS | WS_CLIPCHILDREN);
    if (SUCCEEDED(hr) && window_) {
        video_input_drain_ = CreateWindowW(L"STATIC", nullptr, 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, nullptr, nullptr);
        if (!video_input_drain_) hr = HRESULT_FROM_WIN32(GetLastError());
        if (SUCCEEDED(hr)) {
            SetWindowLongPtrW(video_input_drain_, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(parent));
            if (!SetWindowSubclass(video_input_drain_, video_input_drain_proc, 1, reinterpret_cast<DWORD_PTR>(this))) hr = E_FAIL;
        }
        if (SUCCEEDED(hr)) hr = window_->put_MessageDrain(reinterpret_cast<OAHWND>(video_input_drain_));
    }
    RECT bounds{};
    GetClientRect(parent, &bounds);
    if (SUCCEEDED(hr) && window_) hr = window_->SetWindowPosition(0, 0, bounds.right, bounds.bottom);
    if (SUCCEEDED(hr) && window_) hr = window_->put_Visible(OATRUE);
    if (SUCCEEDED(hr) && debug_registration_) hr = graph_registration_.register_graph(graph_.Get());
    if (SUCCEEDED(hr)) hr = control_->Run();
    if (SUCCEEDED(hr) && windowless_requested_ && picture_overlay()) hr = windowless_renderer_.set_picture_overlay(picture_overlay(), picture_opacity_, crosshair_enabled_);
    else if (SUCCEEDED(hr) && windowless_requested_ && crosshair_enabled_) hr = windowless_renderer_.set_crosshair(true);
    if (FAILED(hr)) { stop(); return hr; }
    source_ = source;
    device_id_ = device_id;
    monitor_audio_id_ = monitor_id;
    if (++session_counter_ == 0) ++session_counter_;
    session_id_ = session_counter_;
    parent_ = parent;
    running_ = true;
    has_graph_fault_ = false;
    if (!callback_) software_mirror_ = false;
    if (preview_zoomed_ && !zoom_driver_) {
        const unsigned int zoom_percent = zoom_percent_;
        preview_zoomed_ = false;
        set_preview_zoom_percent(zoom_percent);
    }
    resize(bounds.right, bounds.bottom);
    if (windowless_host_) ShowWindow(windowless_host_, software_mirror_ ? SW_HIDE : SW_SHOWNA);
    if (window_ && software_mirror_) window_->put_Visible(OAFALSE);
    return S_OK;
}

HRESULT Preview::get_preview_size(long& width, long& height) const {
    if (!running_ || !graph_) return VFW_E_NOT_CONNECTED;
    if (windowless_renderer_.control()) {
        long w = 0, h = 0;
        const HRESULT hr = windowless_renderer_.control()->GetNativeVideoSize(&w, &h, nullptr, nullptr);
        if (FAILED(hr)) return hr;
        if (w <= 0 || h <= 0) return E_FAIL;
        width = w; height = h;
        return S_OK;
    }
    ComPtr<IBasicVideo> video;
    HRESULT hr = graph_.As(&video);
    long actual_width = 0, actual_height = 0;
    if (SUCCEEDED(hr)) hr = video->GetVideoSize(&actual_width, &actual_height);
    if (SUCCEEDED(hr) && (actual_width <= 0 || actual_height <= 0)) hr = E_FAIL;
    if (SUCCEEDED(hr)) { width = actual_width; height = actual_height; }
    return hr;
}

RECT Preview::display_rect(int width, int height) const {
    long video_width = aspect_width_, video_height = aspect_height_;
    if (!video_width && windowless_renderer_.control()) {
        long native_width = 0, native_height = 0;
        windowless_renderer_.control()->GetNativeVideoSize(&native_width, &native_height, &video_width, &video_height);
        if (video_width <= 0 || video_height <= 0) { video_width = native_width; video_height = native_height; }
    }
    ComPtr<IBasicVideo2> video2;
    if (!video_width && graph_ && SUCCEEDED(graph_.As(&video2))) video2->GetPreferredAspectRatio(&video_width, &video_height);
    if (video_width <= 0 || video_height <= 0) {
        ComPtr<IBasicVideo> video;
        if (graph_ && SUCCEEDED(graph_.As(&video))) video->GetVideoSize(&video_width, &video_height);
    }
    return fit_video_rect(width, height, video_width, video_height, preserve_aspect_);
}

HRESULT Preview::set_aspect_ratio(long width, long height) {
    if (width < 0 || height < 0 || width > 10000 || height > 10000 || ((width == 0) != (height == 0))) return E_INVALIDARG;
    aspect_width_ = width;
    aspect_height_ = height;
    RECT bounds{};
    if (parent_ && GetClientRect(parent_, &bounds)) resize(bounds.right, bounds.bottom);
    return S_OK;
}

void Preview::resize(int width, int height) {
    if (width <= 0 || height <= 0) return;
    const RECT rect = display_rect(width, height);
    if (window_) window_->SetWindowPosition(rect.left, rect.top, rect.right - rect.left, rect.bottom - rect.top);
    else if (windowless_host_ && windowless_renderer_.control()) {
        const int w = rect.right - rect.left, h = rect.bottom - rect.top;
        if (w <= 0 || h <= 0) return;
        SetWindowPos(windowless_host_, nullptr, rect.left, rect.top, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
        RECT target{0, 0, w, h};
        windowless_renderer_.control()->SetVideoPosition(nullptr, &target);
    }
}

RECT Preview::zoom_source_rect(long width, long height, unsigned int percent) const {
    double fx = zoom_focus_x_, fy = zoom_focus_y_;
    if (!(fx >= 0.0 && fx <= 1.0)) fx = 0.5;
    if (!(fy >= 0.0 && fy <= 1.0)) fy = 0.5;
    const long source_width = (std::max)(2L, width * 100L / static_cast<long>(percent));
    const long source_height = (std::max)(2L, height * 100L / static_cast<long>(percent));
    long left = static_cast<long>(fx * (width - source_width));
    long top = static_cast<long>(fy * (height - source_height));
    left = (std::max)(0L, (std::min)(left, width - source_width));
    top = (std::max)(0L, (std::min)(top, height - source_height));
    return RECT{left, top, left + source_width, top + source_height};
}

void Preview::set_zoom_focus(double focus_x, double focus_y) {
    if (!(focus_x >= 0.0 && focus_x <= 1.0)) focus_x = 0.5;
    if (!(focus_y >= 0.0 && focus_y <= 1.0)) focus_y = 0.5;
    if (focus_x == zoom_focus_x_ && focus_y == zoom_focus_y_) return;
    ++geometry_revision_;
    zoom_focus_x_ = focus_x;
    zoom_focus_y_ = focus_y;
    if (hevc_video_callback_) hevc_video_callback_->set_video_zoom_focus(zoom_focus_x_, zoom_focus_y_);
    apply_zoom_focus();
}

HRESULT Preview::apply_zoom_focus() {
    if (!running_ || !graph_ || zoom_percent_ <= 100) return S_OK;
    if (windowless_renderer_.control()) {
        long width = 0, height = 0;
        HRESULT hr = get_preview_size(width, height);
        if (FAILED(hr) || width < 2 || height < 2) return E_INVALIDARG;
        RECT source = zoom_source_rect(width, height, zoom_percent_);
        hr = windowless_renderer_.control()->SetVideoPosition(&source, nullptr);
        if (SUCCEEDED(hr) && parent_) InvalidateRect(parent_, nullptr, TRUE);
        return hr;
    }
    ComPtr<IBasicVideo> video;
    HRESULT hr = graph_.As(&video);
    long width = 0, height = 0;
    if (SUCCEEDED(hr)) hr = video->GetVideoSize(&width, &height);
    if (FAILED(hr) || width < 2 || height < 2) return E_INVALIDARG;
    const RECT source = zoom_source_rect(width, height, zoom_percent_);
    hr = video->SetSourcePosition(source.left, source.top, source.right - source.left, source.bottom - source.top);
    if (SUCCEEDED(hr) && parent_) InvalidateRect(parent_, nullptr, TRUE);
    return hr;
}

HRESULT Preview::set_preview_zoomed(bool zoomed) {
    return set_preview_zoom_percent(zoomed ? 200u : 100u);
}

HRESULT Preview::set_preview_zoom_percent(unsigned int percent) {
    if (!running_ || !graph_) return VFW_E_NOT_CONNECTED;
    if (percent < 100 || percent > 400) return E_INVALIDARG;
    if (percent != zoom_percent_) ++geometry_revision_;
    if (windowless_renderer_.control()) {
        long width = 0, height = 0;
        HRESULT hr = get_preview_size(width, height);
        if (SUCCEEDED(hr) && (width < 2 || height < 2)) hr = E_INVALIDARG;
        RECT source = zoom_source_rect(width, height, percent);
        if (SUCCEEDED(hr)) hr = windowless_renderer_.control()->SetVideoPosition(&source, nullptr);
        if (SUCCEEDED(hr)) {
            preview_zoomed_ = percent > 100;
            zoom_percent_ = percent;
            if (hevc_video_callback_) { hevc_video_callback_->set_video_zoom(percent); hevc_video_callback_->set_video_zoom_focus(zoom_focus_x_, zoom_focus_y_); }
            zoom_driver_ = false;
            if (parent_) InvalidateRect(parent_, nullptr, TRUE);
        }
        return hr;
    }
    ComPtr<IBasicVideo> video;
    HRESULT hr = graph_.As(&video);
    long width = 0, height = 0;
    if (SUCCEEDED(hr)) hr = video->GetVideoSize(&width, &height);
    if (SUCCEEDED(hr) && (width < 2 || height < 2)) hr = E_INVALIDARG;
    if (SUCCEEDED(hr)) {
        if (percent == 100) {
            hr = video->SetDefaultSourcePosition();
        } else {
            const RECT source = zoom_source_rect(width, height, percent);
            hr = video->SetSourcePosition(source.left, source.top, source.right - source.left, source.bottom - source.top);
        }
    }
    if (SUCCEEDED(hr)) {
        preview_zoomed_ = percent > 100;
        zoom_percent_ = percent;
        if (hevc_video_callback_) { hevc_video_callback_->set_video_zoom(percent); hevc_video_callback_->set_video_zoom_focus(zoom_focus_x_, zoom_focus_y_); }
        zoom_driver_ = false;
        if (parent_) InvalidateRect(parent_, nullptr, TRUE);
    }
    return hr;
}

HRESULT Preview::adjust_zoom(int direction, bool& driver_zoom, unsigned int& percent) {
    driver_zoom = false;
    percent = zoom_percent_;
    if (!running_) return VFW_E_NOT_CONNECTED;
    if (direction == 0) return S_OK;
    // Wheel zoom is always a software crop so it can follow the mouse focus consistently
    // across preview, recording and agent frames. Driver CameraControl_Zoom stays available
    // through the agent interface for callers that explicitly request optical/driver zoom.
    zoom_driver_ = false;
    const int next = static_cast<int>(zoom_percent_) + (direction > 0 ? 25 : -25);
    const unsigned int target = static_cast<unsigned int>((std::max)(100, (std::min)(400, next)));
    const HRESULT hr = set_preview_zoom_percent(target);
    percent = target;
    return hr;
}

HRESULT Preview::set_software_mirror(bool enabled) {
    if (!running_ || (!window_ && !windowless_host_) || !callback_) return VFW_E_NOT_CONNECTED;
    if (enabled == software_mirror_) return S_OK;
    ++geometry_revision_;
    if (preview_paused_) {
        const HRESULT hr = mirror_frame_horizontal(paused_frame_);
        if (FAILED(hr)) return hr;
    }
    const bool visible = !enabled && !preview_paused_ && !software_presentation_;
    if (window_) {
        const HRESULT hr = window_->put_Visible(visible ? OATRUE : OAFALSE);
        if (FAILED(hr)) {
            if (preview_paused_) mirror_frame_horizontal(paused_frame_);
            return hr;
        }
    } else ShowWindow(windowless_host_, visible ? SW_SHOWNA : SW_HIDE);
    software_mirror_ = enabled;
    if (hevc_video_callback_) hevc_video_callback_->set_video_mirror(enabled);
    if (parent_) InvalidateRect(parent_, nullptr, TRUE);
    return S_OK;
}

HRESULT Preview::set_software_presentation(bool enabled) {
    if (!running_ || (!window_ && !windowless_host_) || !callback_) return VFW_E_NOT_CONNECTED;
    if (enabled == software_presentation_) return S_OK;
    const bool visible = !enabled && !preview_paused_ && !software_mirror_;
    HRESULT hr = S_OK;
    if (window_) hr = window_->put_Visible(visible ? OATRUE : OAFALSE);
    else ShowWindow(windowless_host_, visible ? SW_SHOWNA : SW_HIDE);
    if (FAILED(hr)) return hr;
    software_presentation_ = enabled;
    if (parent_) InvalidateRect(parent_, nullptr, TRUE);
    return S_OK;
}

HRESULT Preview::set_preview_paused(bool paused) {
    if (!running_ || (!window_ && !windowless_host_)) return VFW_E_NOT_CONNECTED;
    if (paused == preview_paused_) return S_OK;
    const std::uint64_t session = session_id_;
    ComPtr<IVideoWindow> window = window_;
    VideoFrame frame{};
    HRESULT hr = paused ? get_frame(frame, 2000, 0, false) : S_OK;
    if (FAILED(hr)) return hr;
    if (!running_ || session != session_id_ || window_.Get() != window.Get()) return VFW_E_NOT_CONNECTED;
    if (window) hr = window->put_Visible(paused || software_mirror_ || software_presentation_ ? OAFALSE : OATRUE);
    else ShowWindow(windowless_host_, paused || software_mirror_ || software_presentation_ ? SW_HIDE : SW_SHOWNA);
    if (FAILED(hr)) return hr;
    if (!running_ || session != session_id_ || window_.Get() != window.Get()) return VFW_E_NOT_CONNECTED;
    paused_frame_ = std::move(frame);
    preview_paused_ = paused;
    if (parent_) InvalidateRect(parent_, nullptr, TRUE);
    return S_OK;
}

void Preview::set_preserve_aspect(bool enabled) {
    preserve_aspect_ = enabled;
    RECT bounds{};
    if (parent_ && GetClientRect(parent_, &bounds)) resize(bounds.right, bounds.bottom);
}

void Preview::stop() {
    software_presentation_ = false;
    if (running_ && control_memory_enabled_ && !control_restore_failed_) control_memory_status_ = save_remembered_controls();
    graph_registration_.reset();
    if (control_) control_->Stop();
    finish_hevc_recording();
    still_branch_.reset();
    if (grabber_) grabber_->SetCallback(nullptr, 1);
    windowless_renderer_.reset();
    if (windowless_host_) { RemoveWindowSubclass(windowless_host_, windowless_host_proc, 1); DestroyWindow(windowless_host_); windowless_host_ = nullptr; }
    if (window_) {
        window_->put_MessageDrain(0);
        window_->put_Visible(OAFALSE);
        window_->put_Owner(0);
    }
    window_.Reset();
    if (video_input_drain_) { DestroyWindow(video_input_drain_); video_input_drain_ = nullptr; }
    control_.Reset();
    grabber_.Reset();
    callback_.Reset();
    monitor_tee_.Reset();
    monitor_renderer_.Reset();
    graph_.Reset();
    source_.Reset();
    recording_file_guard_.close();
    recording_ = false;
    preview_paused_ = false;
    paused_frame_ = {};
    parent_ = nullptr;
    device_id_.clear();
    monitor_audio_id_.clear();
    session_id_ = 0;
    running_ = false;
}

HRESULT Preview::save_remembered_controls() {
    try {
        SavedCameraControls saved;
        bool skipped = false;
        for (const auto& def : agent_control_definitions()) {
            VideoControl control{};
            HRESULT hr = def.kind == ControlKind::Camera ? get_camera_control(def.id, control) : get_video_control(def.id, control);
            if (FAILED(hr) && hr != E_NOINTERFACE && hr != E_NOTIMPL && hr != E_INVALIDARG && hr != HRESULT_FROM_WIN32(ERROR_NOT_FOUND)) return hr;
            if (SUCCEEDED(hr)) {
                const bool valid_mode = (control.flags == VideoProcAmp_Flags_Auto || control.flags == VideoProcAmp_Flags_Manual) && (control.capabilities & control.flags);
                const bool valid_manual = control.flags != VideoProcAmp_Flags_Manual || (control.step > 0 && control.value >= control.minimum && control.value <= control.maximum &&
                    (static_cast<long long>(control.value) - control.minimum) % control.step == 0);
                if (valid_mode && valid_manual) saved.push_back({def.kind, def.id, control.value, control.flags});
                else skipped = true;
            }
        }
        if (saved.empty()) return S_FALSE;
        HKEY key = nullptr;
        const LSTATUS error = RegCreateKeyExW(HKEY_CURRENT_USER, control_memory_path_.c_str(), 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr);
        if (error != ERROR_SUCCESS) return HRESULT_FROM_WIN32(error);
        const HRESULT hr = save_camera_controls(key, device_id_, saved);
        RegCloseKey(key);
        return SUCCEEDED(hr) && skipped ? S_FALSE : hr;
    } catch (const std::bad_alloc&) { return E_OUTOFMEMORY; }
}

HRESULT Preview::restore_remembered_controls() {
    HKEY key = nullptr;
    const LSTATUS error = RegOpenKeyExW(HKEY_CURRENT_USER, control_memory_path_.c_str(), 0, KEY_QUERY_VALUE, &key);
    if (error == ERROR_FILE_NOT_FOUND) return S_FALSE;
    if (error != ERROR_SUCCESS) return HRESULT_FROM_WIN32(error);
    SavedCameraControls saved;
    HRESULT hr = load_camera_controls(key, device_id_, saved);
    RegCloseKey(key);
    if (hr != S_OK) return hr;
    HRESULT first_error = S_OK;
    const auto session = session_id_;
    for (const auto& item : saved) {
        AgentCommand command{};
        command.kind = AgentCommandKind::SetControl;
        command.expected_session = session;
        command.control_kind = item.kind;
        command.property = item.property;
        command.value = item.value;
        command.flags = item.flags;
        AgentResponse response{};
        hr = execute_agent_command(*this, command, response);
        if (FAILED(hr) && SUCCEEDED(first_error)) first_error = hr;
    }
    return first_error;
}

HRESULT Preview::set_audio_monitor(const std::wstring& id, std::uint64_t expected_session) {
    if (!running_) return VFW_E_NOT_CONNECTED;
    if (recording_ || editing_stream_) return VFW_E_WRONG_STATE;
    if (expected_session != session_id_) return HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);
    if (id == monitor_audio_id_) return S_OK;
    if (!id.empty() && audio_monitoring()) return VFW_E_WRONG_STATE;
    if (!id.empty()) {
        ComPtr<IBaseFilter> audio;
        const HRESULT hr = prepare_audio(id, &audio);
        if (FAILED(hr)) return hr;
    }
    const std::wstring old_monitor = monitor_audio_id_, device = device_id_;
    const HWND parent = parent_;
    ComPtr<IBaseFilter> source = source_;
    editing_stream_ = true;
    stop();
    const HRESULT hr = activate_source(source, device, parent, id);
    if (FAILED(hr)) {
        stop();
        if (FAILED(activate_source(source, device, parent, old_monitor)) && !old_monitor.empty()) {
            stop();
            activate_source(source, device, parent);
        }
    }
    editing_stream_ = false;
    return hr;
}

HRESULT Preview::set_monitor_volume(long volume) {
    if (!running_) return VFW_E_NOT_CONNECTED;
    if (volume < -10000 || volume > 0) return E_INVALIDARG;
    if (audio_monitoring()) {
        ComPtr<IBasicAudio> audio;
        HRESULT hr = monitor_renderer_.As(&audio);
        if (SUCCEEDED(hr)) hr = audio->put_Volume(volume);
        if (FAILED(hr)) return hr;
    }
    monitor_volume_ = volume;
    return S_OK;
}

HRESULT Preview::stop_session(std::uint64_t expected_session) {
    if (!running_) return VFW_E_NOT_CONNECTED;
    if (recording_ || editing_stream_) return VFW_E_WRONG_STATE;
    if (expected_session != session_id_) return HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);
    stop();
    return S_OK;
}

bool Preview::poll_graph_fault(GraphFault& result) {
    if (!running_ || editing_stream_ || !graph_) return false;
    const HRESULT recording_hr = recording_error();
    if (FAILED(recording_hr)) {
        GraphFault fault{};
        fault.kind = GraphFaultKind::StreamError;
        fault.reason = recording_hr;
        fault.during_recording = true;
        graph_fault_ = fault;
        has_graph_fault_ = true;
        stop();
        result = fault;
        return true;
    }
    ComPtr<IMediaEvent> events;
    HRESULT hr = graph_.As(&events);
    GraphFault fault{};
    if (SUCCEEDED(hr)) hr = read_graph_fault(events.Get(), fault);
    if (hr == S_FALSE) return false;
    if (FAILED(hr)) { fault.kind = GraphFaultKind::MonitorError; fault.reason = hr; }
    fault.during_recording = recording_;
    graph_fault_ = fault;
    has_graph_fault_ = true;
    stop();
    result = fault;
    return true;
}

HRESULT Preview::start_recording(const std::wstring& path, const std::wstring& audio_id, const std::wstring& compressor_id, const std::wstring& audio_compressor_id, RecordingFormat format, unsigned int hevc_mbps, AviMaster avi_master, bool still_during_recording, bool external_still) {
    if (!running_) return VFW_E_NOT_CONNECTED;
    if (recording_ || editing_stream_ || still_branch_) return VFW_E_WRONG_STATE;
    if (path.empty()) return E_INVALIDARG;
    if (external_still && !still_during_recording) return E_INVALIDARG;
    if (format != RecordingFormat::Avi && format != RecordingFormat::Wmv9 && format != RecordingFormat::HevcMp4) return E_INVALIDARG;
    if (avi_master != AviMaster::None && avi_master != AviMaster::Audio && avi_master != AviMaster::Video) return E_INVALIDARG;
    if (format == RecordingFormat::Avi && avi_master == AviMaster::Audio && audio_id.empty()) return VFW_E_NOT_FOUND;
    if (format != RecordingFormat::Avi && (!compressor_id.empty() || !audio_compressor_id.empty())) return E_INVALIDARG;
    if (audio_id.empty() && !audio_compressor_id.empty()) return E_INVALIDARG;
    if (audio_monitoring() && !audio_id.empty() && audio_id != monitor_audio_id_) return VFW_E_WRONG_STATE;
    if (still_during_recording) {
        const auto session = session_id_;
        long caps = 0;
        const HRESULT still_hr = get_still_capabilities(caps);
        if (FAILED(still_hr)) return still_hr;
        if (!(caps & (external_still ? VideoControlFlag_ExternalTriggerEnable : VideoControlFlag_Trigger))) return HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED);
        if (!running_ || session_id_ != session) return HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);
    }
    ComPtr<IBaseFilter> audio_source;
    if (!audio_id.empty()) {
        const HRESULT audio_hr = prepare_audio(audio_id, &audio_source);
        if (FAILED(audio_hr)) return audio_hr;
    }
    if (format == RecordingFormat::HevcMp4) return start_hevc_recording(path, audio_source.Get(), hevc_mbps, still_during_recording, external_still);
    ComPtr<IBaseFilter> compressor;
    if (!compressor_id.empty()) {
        const HRESULT compressor_hr = prepare_compressor(compressor_id, &compressor);
        if (FAILED(compressor_hr)) return compressor_hr;
    }
    ComPtr<IBaseFilter> audio_compressor;
    if (!audio_compressor_id.empty()) {
        const HRESULT codec_hr = prepare_audio_compressor(audio_compressor_id, &audio_compressor);
        if (FAILED(codec_hr)) return codec_hr;
    }
    ComPtr<IWMProfile> profile;
    if (format == RecordingFormat::Wmv9) {
        const std::uint64_t expected = session_id_;
        StreamFormat current{};
        HRESULT profile_hr = get_stream_format(PIN_CATEGORY_CAPTURE, current);
        if (SUCCEEDED(profile_hr)) profile_hr = create_wmv9_profile(current.width, current.height,
            current.frame_interval_100ns > 0 ? current.frame_interval_100ns : 333333, !audio_id.empty(), &profile);
        if (FAILED(profile_hr)) return profile_hr;
        if (!running_ || session_id_ != expected) return HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);
    }
    // Keep the destination identity stable until the graph releases its writer.
    const HRESULT reserved = recording_file_guard_.create(path);
    if (FAILED(reserved)) return reserved;
    const std::wstring previous_device = device_id_;
    const std::wstring previous_monitor = monitor_audio_id_;
    const HWND previous_parent = parent_;
    ComPtr<IBaseFilter> previous_source = source_;
    HRESULT hr = control_->Stop();
    ComPtr<ICaptureGraphBuilder2> builder;
    ComPtr<IBaseFilter> mux;
    ComPtr<IFileSinkFilter> sink;
    if (SUCCEEDED(hr)) hr = CoCreateInstance(CLSID_CaptureGraphBuilder2, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&builder));
    if (SUCCEEDED(hr)) hr = builder->SetFiltergraph(graph_.Get());
    const GUID& subtype = format == RecordingFormat::Wmv9 ? MEDIASUBTYPE_Asf : MEDIASUBTYPE_Avi;
    if (SUCCEEDED(hr)) hr = builder->SetOutputFileName(&subtype, path.c_str(), &mux, &sink);
    if (SUCCEEDED(hr) && format == RecordingFormat::Wmv9) {
        ComPtr<IConfigAsfWriter> config;
        hr = mux.As(&config);
        if (SUCCEEDED(hr)) hr = config->ConfigureFilterUsingProfile(profile.Get());
    }
    if (SUCCEEDED(hr) && compressor) hr = graph_->AddFilter(compressor.Get(), L"Video compressor");
    if (SUCCEEDED(hr)) hr = builder->RenderStream(&PIN_CATEGORY_CAPTURE, &MEDIATYPE_Video, source_.Get(), compressor.Get(), mux.Get());
    if (SUCCEEDED(hr) && audio_source && audio_source.Get() != source_.Get() && !monitor_tee_) hr = graph_->AddFilter(audio_source.Get(), L"Audio source");
    if (SUCCEEDED(hr) && audio_compressor) hr = graph_->AddFilter(audio_compressor.Get(), L"Audio compressor");
    if (SUCCEEDED(hr) && audio_source) hr = monitor_tee_
        ? builder->RenderStream(nullptr, &MEDIATYPE_Audio, monitor_tee_.Get(), audio_compressor.Get(), mux.Get())
        : builder->RenderStream(&PIN_CATEGORY_CAPTURE, &MEDIATYPE_Audio, audio_source.Get(), audio_compressor.Get(), mux.Get());
    if (SUCCEEDED(hr) && format == RecordingFormat::Avi) hr = set_avi_master(mux.Get(), avi_master);
    if (SUCCEEDED(hr) && still_during_recording) hr = attach_recording_still(builder.Get(), external_still);
    if (SUCCEEDED(hr)) hr = control_->Run();
    if (SUCCEEDED(hr)) { recording_ = true; return S_OK; }

    // Rebuild preview after a failed graph change to discard partial connections.
    sink.Reset();
    mux.Reset();
    builder.Reset();
    audio_source.Reset();
    audio_compressor.Reset();
    compressor.Reset();
    stop();
    if (FAILED(activate_source(previous_source, previous_device, previous_parent, previous_monitor)) && !previous_monitor.empty()) {
        stop();
        activate_source(previous_source, previous_device, previous_parent);
    }
    return hr;
}

HRESULT Preview::stop_recording() {
    if (!running_) return VFW_E_NOT_CONNECTED;
    if (!recording_) return VFW_E_WRONG_STATE;
    const std::wstring previous_device = device_id_;
    const std::wstring previous_monitor = monitor_audio_id_;
    const HWND previous_parent = parent_;
    ComPtr<IBaseFilter> previous_source = source_;
    const HRESULT stopped = control_->Stop();
    const HRESULT still_restored = SUCCEEDED(stopped) && still_branch_ && still_branch_->event_mode() ? still_branch_->restore_external() : S_OK;
    const HRESULT finished = finish_hevc_recording();
    stop();
    HRESULT restarted = activate_source(previous_source, previous_device, previous_parent, previous_monitor);
    if (FAILED(restarted) && !previous_monitor.empty()) {
        stop();
        activate_source(previous_source, previous_device, previous_parent);
    }
    const HRESULT capture_error = FAILED(stopped) ? stopped : FAILED(finished) ? finished : still_restored;
    if (FAILED(capture_error)) {
        graph_fault_ = {GraphFaultKind::StreamError, capture_error, true};
        has_graph_fault_ = true;
    }
    return FAILED(capture_error) ? capture_error : restarted;
}

HRESULT Preview::get_frame(VideoFrame& result, std::uint64_t max_age_ms, std::uint64_t after_sequence, bool apply_zoom) const {
    if (!running_) return VFW_E_NOT_CONNECTED;
    if (!grabber_ || !callback_) return E_NOINTERFACE;
    AM_MEDIA_TYPE type{};
    HRESULT hr = grabber_->GetConnectedMediaType(&type);
    if (FAILED(hr)) return hr;
    VideoFrame frame{};
    if (type.formattype == FORMAT_VideoInfo && type.cbFormat >= sizeof(VIDEOINFOHEADER) && type.pbFormat && type.subtype == MEDIASUBTYPE_RGB24) {
        const auto* info = reinterpret_cast<const VIDEOINFOHEADER*>(type.pbFormat);
        const auto& bitmap = info->bmiHeader;
        if (bitmap.biWidth > 0 && bitmap.biHeight != 0 && bitmap.biHeight != (std::numeric_limits<LONG>::min)() && bitmap.biBitCount == 24 && bitmap.biCompression == BI_RGB) {
            const long long stride = (static_cast<long long>(bitmap.biWidth) * 3 + 3) & ~3LL;
            const long long height = bitmap.biHeight < 0 ? -static_cast<long long>(bitmap.biHeight) : bitmap.biHeight;
            if (stride <= (std::numeric_limits<long>::max)() && stride * height <= 256LL * 1024 * 1024) {
                frame.width = bitmap.biWidth;
                frame.height = static_cast<long>(height);
                frame.stride = static_cast<long>(stride);
                frame.bottom_up = bitmap.biHeight > 0;
            }
        }
    }
    CoTaskMemFree(type.pbFormat);
    if (type.pUnk) type.pUnk->Release();
    if (!frame.width) return VFW_E_INVALIDMEDIATYPE;
    CapturedFrame captured;
    hr = callback_->copy(max_age_ms, captured, after_sequence);
    if (FAILED(hr)) return hr;
    const long long required = static_cast<long long>(frame.stride) * frame.height;
    if (captured.pixels.size() < static_cast<size_t>(required)) return VFW_E_BUFFER_UNDERFLOW;
    frame.sequence = captured.sequence;
    frame.received_tick = captured.received_tick;
    frame.received_utc = captured.received_utc;
    frame.pixels = std::move(captured.pixels);
    if (apply_zoom && zoom_percent_ > 100) {
        hr = zoom_frame(frame, zoom_percent_, zoom_focus_x_, zoom_focus_y_);
        if (FAILED(hr)) return hr;
    }
    if (software_mirror_) {
        hr = mirror_frame_horizontal(frame);
        if (FAILED(hr)) return hr;
    }
    result = std::move(frame);
    return S_OK;
}

HRESULT Preview::get_video_control(long property, VideoControl& result) const {
    if (!source_) return VFW_E_NOT_CONNECTED;
    ComPtr<IAMVideoProcAmp> controls;
    HRESULT hr = source_.As(&controls);
    if (FAILED(hr)) return hr;
    VideoControl value{};
    hr = controls->GetRange(property, &value.minimum, &value.maximum, &value.step,
                            &value.default_value, &value.capabilities);
    if (SUCCEEDED(hr)) hr = controls->Get(property, &value.value, &value.flags);
    if (SUCCEEDED(hr)) result = value;
    return hr;
}

HRESULT Preview::set_video_control(long property, long value, long flags) {
    if (!source_) return VFW_E_NOT_CONNECTED;
    ComPtr<IAMVideoProcAmp> controls;
    const HRESULT hr = source_.As(&controls);
    return FAILED(hr) ? hr : controls->Set(property, value, flags);
}

HRESULT Preview::get_camera_control(long property, VideoControl& result) const {
    if (!source_) return VFW_E_NOT_CONNECTED;
    ComPtr<IAMCameraControl> controls;
    HRESULT hr = source_.As(&controls);
    if (FAILED(hr)) return hr;
    VideoControl value{};
    hr = controls->GetRange(property, &value.minimum, &value.maximum, &value.step,
                            &value.default_value, &value.capabilities);
    if (SUCCEEDED(hr)) hr = controls->Get(property, &value.value, &value.flags);
    if (SUCCEEDED(hr)) result = value;
    return hr;
}

HRESULT Preview::set_camera_control(long property, long value, long flags) {
    // Any geometry-control attempt makes existing image coordinates uncertain.
    if (property == CameraControl_Pan || property == CameraControl_Tilt || property == CameraControl_Roll ||
        property == CameraControl_Zoom) ++geometry_revision_;
    if (!source_) return VFW_E_NOT_CONNECTED;
    ComPtr<IAMCameraControl> controls;
    const HRESULT hr = source_.As(&controls);
    return FAILED(hr) ? hr : controls->Set(property, value, flags);
}

HRESULT Preview::get_video_control_pin(IAMVideoControl** control, IPin** pin) const {
    if (!control || !pin) return E_POINTER;
    *control = nullptr; *pin = nullptr;
    if (!running_ || !source_ || !graph_) return VFW_E_NOT_CONNECTED;
    const auto session = session_id_;
    ComPtr<IBaseFilter> source = source_;
    ComPtr<IGraphBuilder> graph = graph_;
    ComPtr<IAMVideoControl> video;
    ComPtr<ICaptureGraphBuilder2> builder;
    ComPtr<IPin> found;
    HRESULT hr = source.As(&video);
    if (SUCCEEDED(hr)) hr = CoCreateInstance(CLSID_CaptureGraphBuilder2, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&builder));
    if (SUCCEEDED(hr)) hr = builder->SetFiltergraph(graph.Get());
    if (SUCCEEDED(hr)) {
        hr = builder->FindPin(source.Get(), PINDIR_OUTPUT, &PIN_CATEGORY_PREVIEW, &MEDIATYPE_Video, FALSE, 0, &found);
        if (hr == E_FAIL) hr = builder->FindPin(source.Get(), PINDIR_OUTPUT, &PIN_CATEGORY_CAPTURE, &MEDIATYPE_Video, FALSE, 0, &found);
    }
    if (!running_ || session_id_ != session || source_.Get() != source.Get()) return HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);
    if (FAILED(hr)) return hr;
    *control = video.Detach();
    *pin = found.Detach();
    return S_OK;
}

HRESULT Preview::get_device_flip(long& capabilities, long& mode) const {
    const auto session = session_id_;
    ComPtr<IAMVideoControl> control;
    ComPtr<IPin> pin;
    HRESULT hr = get_video_control_pin(&control, &pin);
    long caps = 0, value = 0;
    if (SUCCEEDED(hr)) hr = read_video_flip(control.Get(), pin.Get(), caps, value);
    if (!running_ || session_id_ != session) return VFW_E_NOT_CONNECTED;
    if (SUCCEEDED(hr)) { capabilities = caps; mode = value; }
    return hr;
}

HRESULT Preview::set_device_flip(long flag, bool enabled, std::uint64_t expected_session) {
    if (!running_) return VFW_E_NOT_CONNECTED;
    if (recording_ || editing_stream_ || still_branch_) return VFW_E_WRONG_STATE;
    if (expected_session != session_id_) return HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);
    ComPtr<IAMVideoControl> control;
    ComPtr<IPin> pin;
    HRESULT hr = get_video_control_pin(&control, &pin);
    if (FAILED(hr)) return hr;
    bool attempted = false;
    editing_stream_ = true;
    struct ResetFlag { bool& flag; ~ResetFlag() { flag = false; } } reset{editing_stream_};
    hr = set_video_flip(control.Get(), pin.Get(), flag, enabled, attempted,
                        [&] { return running_ && session_id_ == expected_session && !recording_; });
    if (!running_ || session_id_ != expected_session) return HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);
    if (attempted) {
        if (callback_) callback_->clear();
        if (++session_counter_ == 0) ++session_counter_;
        session_id_ = session_counter_;
    }
    return hr;
}

HRESULT Preview::get_still_capabilities(long& capabilities) const {
    if (!running_ || !source_ || !graph_) return VFW_E_NOT_CONNECTED;
    if (editing_stream_) return VFW_E_WRONG_STATE;
    const auto session = session_id_;
    ComPtr<IBaseFilter> source = source_;
    ComPtr<IGraphBuilder> graph = graph_;
    ComPtr<ICaptureGraphBuilder2> builder;
    ComPtr<IPin> pin;
    ComPtr<IAMVideoControl> control;
    HRESULT hr = CoCreateInstance(CLSID_CaptureGraphBuilder2, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&builder));
    if (SUCCEEDED(hr)) hr = builder->SetFiltergraph(graph.Get());
    if (SUCCEEDED(hr)) hr = builder->FindPin(source.Get(), PINDIR_OUTPUT, &PIN_CATEGORY_STILL, &MEDIATYPE_Video, FALSE, 0, &pin);
    if (hr == E_FAIL) hr = VFW_E_NOT_FOUND;
    if (SUCCEEDED(hr)) hr = source.As(&control);
    long found = 0;
    if (SUCCEEDED(hr)) hr = control->GetCaps(pin.Get(), &found);
    if (!running_ || session_id_ != session || source_.Get() != source.Get() || graph_.Get() != graph.Get())
        return HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);
    if (SUCCEEDED(hr)) capabilities = found;
    return hr;
}

HRESULT Preview::show_device_properties(HWND parent) {
    if (!source_) return VFW_E_NOT_CONNECTED;
    // Driver pages can change geometry while their modal message loop serves agents.
    ++geometry_revision_;
    ComPtr<ISpecifyPropertyPages> pages;
    HRESULT hr = source_.As(&pages);
    if (FAILED(hr)) return hr;
    CAUUID ids{};
    hr = pages->GetPages(&ids);
    if (FAILED(hr)) return hr;
    IUnknown* object = source_.Get();
    hr = OleCreatePropertyFrame(parent, 0, 0, L"Device Properties", 1, &object,
                                ids.cElems, ids.pElems, 0, 0, nullptr);
    CoTaskMemFree(ids.pElems);
    return hr;
}

HRESULT Preview::show_stream_properties(const GUID& category, HWND parent) {
    if (!running_) return VFW_E_NOT_CONNECTED;
    if (recording_ || editing_stream_ || still_branch_) return VFW_E_WRONG_STATE;
    if (category != PIN_CATEGORY_CAPTURE && category != PIN_CATEGORY_PREVIEW && category != PIN_CATEGORY_STILL) return E_INVALIDARG;
    ++geometry_revision_;
    ComPtr<ICaptureGraphBuilder2> builder;
    HRESULT hr = CoCreateInstance(CLSID_CaptureGraphBuilder2, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&builder));
    if (SUCCEEDED(hr)) hr = builder->SetFiltergraph(graph_.Get());
    ComPtr<ISpecifyPropertyPages> pages;
    if (SUCCEEDED(hr) && category == PIN_CATEGORY_STILL) {
        ComPtr<IPin> pin;
        hr = builder->FindPin(source_.Get(), PINDIR_OUTPUT, &category, &MEDIATYPE_Video, FALSE, 0, &pin);
        if (hr == E_FAIL) hr = VFW_E_NOT_FOUND;
        if (SUCCEEDED(hr)) hr = pin.As(&pages);
    } else if (SUCCEEDED(hr)) hr = builder->FindInterface(&category, &MEDIATYPE_Video, source_.Get(), IID_PPV_ARGS(&pages));
    if (FAILED(hr)) return hr;
    CAUUID ids{};
    hr = pages->GetPages(&ids);
    if (FAILED(hr)) return hr;
    if (!ids.cElems || !ids.pElems) { CoTaskMemFree(ids.pElems); return E_NOTIMPL; }
    ComPtr<IMediaControl> control = control_;
    hr = control->Stop();
    if (FAILED(hr)) { CoTaskMemFree(ids.pElems); return hr; }
    if (callback_) callback_->clear();
    IUnknown* object = pages.Get();
    editing_stream_ = true;
    const HRESULT dialog_hr = OleCreatePropertyFrame(parent, 0, 0, L"Video Format", 1, &object,
                                                      ids.cElems, ids.pElems, 0, 0, nullptr);
    editing_stream_ = false;
    CoTaskMemFree(ids.pElems);
    if (!running_ || control_.Get() != control.Get()) return VFW_E_NOT_CONNECTED;
    hr = control->Run();
    if (FAILED(hr)) { stop(); return hr; }
    if (++session_counter_ == 0) ++session_counter_;
    session_id_ = session_counter_;
    return dialog_hr;
}

HRESULT Preview::get_stream_config(const GUID& category, IAMStreamConfig** result) const {
    if (!result) return E_POINTER;
    *result = nullptr;
    if (!running_) return VFW_E_NOT_CONNECTED;
    if (category != PIN_CATEGORY_CAPTURE && category != PIN_CATEGORY_PREVIEW) return E_INVALIDARG;
    ComPtr<ICaptureGraphBuilder2> builder;
    HRESULT hr = CoCreateInstance(CLSID_CaptureGraphBuilder2, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&builder));
    if (SUCCEEDED(hr)) hr = builder->SetFiltergraph(graph_.Get());
    if (SUCCEEDED(hr)) hr = builder->FindInterface(&category, &MEDIATYPE_Video, source_.Get(), IID_PPV_ARGS(result));
    return hr;
}

HRESULT Preview::get_stream_formats(const GUID& category, std::vector<StreamFormat>& result) const {
    ComPtr<IAMStreamConfig> config;
    HRESULT hr = get_stream_config(category, &config);
    if (FAILED(hr)) return hr;
    int count = 0, bytes = 0;
    hr = config->GetNumberOfCapabilities(&count, &bytes);
    if (FAILED(hr)) return hr;
    if (count < 0 || count > 4096 || bytes <= 0 || bytes > 65536) return HRESULT_FROM_WIN32(ERROR_INVALID_DATA);
    std::vector<BYTE> capabilities(static_cast<size_t>(bytes));
    std::vector<StreamFormat> formats;
    for (int i = 0; i < count; ++i) {
        MediaTypeOwner type;
        hr = config->GetStreamCaps(i, &type.value, capabilities.data());
        if (FAILED(hr)) return hr;
        if (!type.value) return E_UNEXPECTED;
        StreamFormat format{};
        if (describe_format(*type.value, i, format)) formats.push_back(format);
    }
    result = std::move(formats);
    return S_OK;
}

HRESULT Preview::get_stream_format(const GUID& category, StreamFormat& result) const {
    ComPtr<IAMStreamConfig> config;
    HRESULT hr = get_stream_config(category, &config);
    if (FAILED(hr)) return hr;
    MediaTypeOwner type;
    hr = config->GetFormat(&type.value);
    if (FAILED(hr)) return hr;
    if (!type.value || !describe_format(*type.value, -1, result)) return VFW_E_INVALIDMEDIATYPE;
    return S_OK;
}

HRESULT Preview::set_stream_format(const GUID& category, int index, std::uint64_t expected_session) {
    if (!running_) return VFW_E_NOT_CONNECTED;
    if (recording_ || editing_stream_) return VFW_E_WRONG_STATE;
    if (expected_session != session_id_) return HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);
    if (index < 0) return E_INVALIDARG;
    ComPtr<IAMStreamConfig> config;
    HRESULT hr = get_stream_config(category, &config);
    if (FAILED(hr)) return hr;
    int count = 0, bytes = 0;
    hr = config->GetNumberOfCapabilities(&count, &bytes);
    if (FAILED(hr)) return hr;
    if (count < 0 || count > 4096 || bytes <= 0 || bytes > 65536 || index >= count) return E_INVALIDARG;
    std::vector<BYTE> capabilities(static_cast<size_t>(bytes));
    MediaTypeOwner requested, original;
    hr = config->GetStreamCaps(index, &requested.value, capabilities.data());
    if (FAILED(hr)) return hr;
    StreamFormat description{};
    if (!requested.value || !describe_format(*requested.value, index, description)) return VFW_E_INVALIDMEDIATYPE;
    hr = config->GetFormat(&original.value);
    if (FAILED(hr)) return hr;
    if (!original.value) return E_UNEXPECTED;
    const std::wstring saved_device = device_id_;
    const std::wstring saved_monitor = monitor_audio_id_;
    const HWND saved_parent = parent_;
    ComPtr<IBaseFilter> source = source_;
    editing_stream_ = true;
    struct ResetFlag { bool& flag; ~ResetFlag() { flag = false; } } reset{editing_stream_};
    ComPtr<IMediaControl> control = control_;
    hr = control->Stop();
    if (!running_ || control_.Get() != control.Get()) return VFW_E_NOT_CONNECTED;
    if (FAILED(hr)) return hr;
    control.Reset();
    stop();
    hr = config->SetFormat(requested.value);
    if (SUCCEEDED(hr)) hr = activate_source(source, saved_device, saved_parent, saved_monitor);
    if (FAILED(hr)) {
        // The source must be disconnected before restoring its original type.
        stop();
        HRESULT restored = config->SetFormat(original.value);
        if (SUCCEEDED(restored)) restored = activate_source(source, saved_device, saved_parent, saved_monitor);
        if (FAILED(restored) && !saved_monitor.empty()) {
            stop();
            restored = activate_source(source, saved_device, saved_parent);
        }
        if (FAILED(restored)) stop();
        return hr;
    }
    return S_OK;
}

}
