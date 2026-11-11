#include "recording_callback.h"
#include "audio_preroll.h"
#include "frame_zoom.h"
#include "frame_mirror.h"
#include <cmath>
#include <limits>

namespace tycapture {

HRESULT RecordingCallback::QueryInterface(REFIID iid, void** object) {
    if (!object) return E_POINTER;
    *object = nullptr;
    if (iid == IID_IUnknown || iid == __uuidof(SampleGrabberCallback)) {
        *object = static_cast<SampleGrabberCallback*>(this);
        AddRef();
        return S_OK;
    }
    return E_NOINTERFACE;
}

ULONG RecordingCallback::AddRef() { return static_cast<ULONG>(InterlockedIncrement(&references_)); }
ULONG RecordingCallback::Release() {
    const long refs = InterlockedDecrement(&references_);
    if (!refs) delete this;
    return static_cast<ULONG>(refs);
}
HRESULT RecordingCallback::SampleCB(double, IMediaSample*) { return E_NOTIMPL; }

HRESULT RecordingCallback::BufferCB(double time, BYTE* buffer, long length) {
    const double limit = static_cast<double>((std::numeric_limits<std::int64_t>::max)()) / 10000000.0;
    if (!buffer || length <= 0 || !std::isfinite(time) || time <= -limit || time >= limit) return S_OK;
    const auto timestamp = static_cast<std::int64_t>(time * 10000000.0);
    const auto size = static_cast<std::size_t>(length);
    if (stream_ == RecordingStream::Audio) {
        AudioPreroll trimmed{};
        if (!trim_audio_preroll(timestamp, size, audio_rate_, audio_block_align_, trimmed)) recorder_.report_error(E_INVALIDARG);
        else if (trimmed.skip_bytes < size) recorder_.submit(stream_, trimmed.timestamp, buffer + trimmed.skip_bytes, size - trimmed.skip_bytes);
    } else if (time >= 0) {
        const unsigned int percent = zoom_percent_.load(std::memory_order_relaxed);
        const bool mirror = mirror_.load(std::memory_order_relaxed);
        const double focus_x = focus_x_.load(std::memory_order_relaxed);
        const double focus_y = focus_y_.load(std::memory_order_relaxed);
        if (percent <= 100 && !mirror) recorder_.submit(stream_, timestamp, buffer, size);
        else {
            try {
                VideoFrame frame{};
                frame.width = video_width_; frame.height = video_height_;
                frame.stride = (video_width_ * 3 + 3) & ~3;
                frame.bottom_up = video_bottom_up_;
                frame.pixels.assign(buffer, buffer + size);
                HRESULT hr = percent > 100 ? zoom_frame(frame, percent, focus_x, focus_y) : S_OK;
                if (SUCCEEDED(hr) && mirror) hr = mirror_frame_horizontal(frame);
                if (FAILED(hr)) recorder_.report_error(hr);
                else recorder_.submit(stream_, timestamp, frame.pixels.data(), frame.pixels.size());
            } catch (const std::bad_alloc&) { recorder_.report_error(E_OUTOFMEMORY); }
        }
    }
    return S_OK;
}

}
