#pragma once

#include "sample_grabber.h"
#include "frame_buffer.h"
#include "still_event_queue.h"

namespace tycapture {

class FrameCallback final : public SampleGrabberCallback {
public:
    explicit FrameCallback(bool queue_events = false) : queue_events_(queue_events), events_(8, 64u * 1024 * 1024) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** object) override;
    ULONG STDMETHODCALLTYPE AddRef() override;
    ULONG STDMETHODCALLTYPE Release() override;
    HRESULT STDMETHODCALLTYPE SampleCB(double time, IMediaSample* sample) override;
    HRESULT STDMETHODCALLTYPE BufferCB(double time, BYTE* buffer, long length) override;
    HRESULT copy(std::uint64_t max_age_ms, CapturedFrame& output, std::uint64_t after_sequence = 0) const;
    HRESULT pop_event(CapturedFrame& output);
    void clear() { frames_.clear(); }
private:
    volatile long references_ = 1;
    FrameBuffer frames_;
    bool queue_events_ = false;
    StillEventQueue events_;
};

}
