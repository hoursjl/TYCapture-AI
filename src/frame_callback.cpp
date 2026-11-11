#include "frame_callback.h"
#include <new>

namespace tycapture {

HRESULT FrameCallback::QueryInterface(REFIID iid, void** object) {
    if (!object) return E_POINTER;
    *object = nullptr;
    if (iid == IID_IUnknown || iid == __uuidof(SampleGrabberCallback)) {
        *object = static_cast<SampleGrabberCallback*>(this);
        AddRef();
        return S_OK;
    }
    return E_NOINTERFACE;
}

ULONG FrameCallback::AddRef() { return static_cast<ULONG>(InterlockedIncrement(&references_)); }
ULONG FrameCallback::Release() {
    const long refs = InterlockedDecrement(&references_);
    if (!refs) delete this;
    return static_cast<ULONG>(refs);
}
HRESULT FrameCallback::SampleCB(double, IMediaSample*) { return E_NOTIMPL; }
HRESULT FrameCallback::BufferCB(double, BYTE* buffer, long length) {
    if (!buffer || length <= 0) return S_OK;
    FILETIME time{};
    GetSystemTimeAsFileTime(&time);
    ULARGE_INTEGER utc{};
    utc.LowPart = time.dwLowDateTime;
    utc.HighPart = time.dwHighDateTime;
    if (queue_events_) {
        events_.push(buffer, static_cast<size_t>(length), GetTickCount64(), utc.QuadPart);
        return S_OK;
    }
    try { frames_.store(buffer, static_cast<size_t>(length), GetTickCount64(), utc.QuadPart); }
    catch (const std::bad_alloc&) { return E_OUTOFMEMORY; }
    return S_OK;
}

HRESULT FrameCallback::pop_event(CapturedFrame& output) {
    return queue_events_ ? events_.pop(output) : VFW_E_WRONG_STATE;
}

HRESULT FrameCallback::copy(std::uint64_t max_age_ms, CapturedFrame& output, std::uint64_t after_sequence) const {
    try { return frames_.copy(GetTickCount64(), max_age_ms, output, after_sequence); }
    catch (const std::bad_alloc&) { return E_OUTOFMEMORY; }
}

}
