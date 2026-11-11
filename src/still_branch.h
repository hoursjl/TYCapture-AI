#pragma once
#include "frame_callback.h"
#include <wrl/client.h>

namespace tycapture {
class StillBranch {
public:
    StillBranch() = default;
    StillBranch(const StillBranch&) = delete;
    StillBranch& operator=(const StillBranch&) = delete;
    ~StillBranch();
    // The graph must be stopped; rebuild it after a failed attachment or reset.
    HRESULT attach(IGraphBuilder* graph, ICaptureGraphBuilder2* builder, IBaseFilter* source, bool queue_events = false);
    HRESULT trigger();
    HRESULT copy(CapturedFrame& frame) const;
    HRESULT copy_event(std::uint64_t after_sequence, CapturedFrame& frame) const;
    HRESULT pop_event(CapturedFrame& frame);
    HRESULT enable_external();
    HRESULT restore_external();
    bool event_mode() const { return queue_events_; }
    HRESULT complete();
    HRESULT media_type(AM_MEDIA_TYPE& type) const;
    void reset();
private:
    Microsoft::WRL::ComPtr<IAMVideoControl> control_;
    Microsoft::WRL::ComPtr<IPin> pin_;
    Microsoft::WRL::ComPtr<SampleGrabber> grabber_;
    Microsoft::WRL::ComPtr<FrameCallback> callback_;
    bool triggered_ = false;
    bool queue_events_ = false;
    bool external_changed_ = false;
    long external_original_ = 0;
};
}
