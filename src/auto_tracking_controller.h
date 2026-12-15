#pragma once
#include "auto_tracking_worker.h"
#include "multi_target_tracker.h"
namespace tycapture {
struct AutoTrackingFrame {
    std::shared_ptr<const VideoFrame> frame;
    std::vector<AutoTrackSnapshot> tracks;
    std::uint64_t mode_generation = 0, work_generation = 0, completed_tick = 0;
};
struct AutoTrackLease {
    std::shared_ptr<const AutoTrackingFrame> packet;
    AutoTrackSnapshot track;
};
// UI-thread owner. Packet/core changes commit together after all allocations succeed.
class AutoTrackingController {
public:
    explicit AutoTrackingController(AutoTrackingBackendFactory = {}, AutoTrackingClock = {});
    ~AutoTrackingController();
    HRESULT start();
    void stop();
    // Relinquish every mutable alias to these BGR24 pixels before transfer.
    HRESULT submit_exclusive(std::unique_ptr<VideoFrame>, std::uint64_t now);
    void poll(std::uint64_t now);
    void invalidate_sources(const char* reason);
    void set_completion_window(HWND w, UINT m) { worker_.set_completion_window(w,m); }
    void request_close();
    bool enabled() const noexcept { return core_.enabled(); }
    std::uint64_t auto_session() const noexcept { return activation_; }
    bool finished() const { return worker_.finished(); }
    bool join_for(unsigned ms) { return worker_.join_for(ms); }
    HRESULT last_error() const noexcept { return last_error_; }
    AutoTrackingWorkerStats worker_stats() const { return worker_.stats(); }
    std::shared_ptr<const AutoTrackingFrame> latest_frame() const { return packet_; }
    // Display-only history always retains its matching analyzed canvas.
    std::shared_ptr<const AutoTrackingFrame> presentation_frame(std::uint64_t now) const;
    HRESULT list(std::uint64_t now, std::vector<AutoTrackSnapshot>&) const;
    HRESULT acquire_target(std::uint64_t track_id, std::uint64_t now, std::shared_ptr<const AutoTrackLease>&);
    HRESULT validate_target(const AutoTrackLease&, std::uint64_t now) const;
private:
    AutoTrackingWorker worker_;
    MultiTargetTracker core_;
    std::shared_ptr<const AutoTrackingFrame> packet_, presentation_;
    std::weak_ptr<const AutoTrackLease> encode_;
    std::array<VideoFrameSource,4> submitted_{};
    long width_ = 0, height_ = 0;
    std::uint64_t activation_ = 0, generation_ = 0, last_frame_sequence_ = 0;
    bool closed_ = false;
    HRESULT last_error_ = S_OK;
};
}
