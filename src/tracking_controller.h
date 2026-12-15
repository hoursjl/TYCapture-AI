#pragma once
#include "focus_target.h"
#include "tracking_worker.h"

namespace tycapture {
struct TrackingAcceptedPair {
    TrackingAnalyzedResult analyzed;
    // This snapshot describes these pixels even after later position updates.
    FocusTargetSnapshot snapshot;
};
struct TrackingTargetLease {
    std::shared_ptr<const TrackingAcceptedPair> pair;
};
// All controller and FocusTarget calls belong to their UI owner thread.
class TrackingController {
public:
    explicit TrackingController(FocusTarget&, TrackingBackendFactory factory = {}, TrackingClock clock = {});
    ~TrackingController();
    TrackingController(const TrackingController&) = delete;
    TrackingController& operator=(const TrackingController&) = delete;
    // Preparation holds metadata only; the fixed target remains usable.
    HRESULT prepare(const VideoFrameSource& current_source);
    bool ready() const;
    bool preparing() const;
    bool blocks_candidate_analysis() const;
    // UI obtains a fresh processed full-canvas frame only after ready().
    HRESULT begin(const VideoFrame& fresh_frame, std::uint64_t now);
    HRESULT submit(const VideoFrame&, std::uint64_t now);
    // Trusted UI handoff only: relinquish every mutable pixel alias before calling.
    // submit(const&) remains the deep-copy boundary for other callers.
    HRESULT submit_exclusive(std::unique_ptr<VideoFrame>, std::uint64_t now);
    void poll(std::uint64_t now);
    void cancel(const char* reason = "tracking_canceled");
    HRESULT stop_and_fix(std::uint64_t now);
    void request_close();
    bool finished() const { return worker_.finished(); }
    bool join_for(unsigned timeout_ms) { return worker_.join_for(timeout_ms); }
    HRESULT last_error() const { return last_error_; }
    void set_completion_window(HWND window,UINT message) { worker_.set_completion_window(window,message); }
    TrackingWorkerStats worker_stats() const { return worker_.stats(); }
    // UI retains at most one preview reference, replacing it on each presentation.
    std::shared_ptr<const TrackingAnalyzedResult> latest_preview() const { return preview_; }
    std::shared_ptr<const TrackingAcceptedPair> latest_accepted() const { return accepted_; }
    // At most one encode lease may survive; recheck immediately before its header.
    HRESULT acquire_target(std::uint64_t now, std::uint64_t max_age_ms, std::shared_ptr<const TrackingTargetLease>&);
    HRESULT validate_target(const TrackingTargetLease&, std::uint64_t now, std::uint64_t max_age_ms) const;
private:
    enum class Phase { Idle, Preparing, Ready, Initializing, Running, Closed };
    bool current() const;
    void abandon(HRESULT status, const char* reason, bool restore);
    HRESULT submit_input(const VideoFrame&,std::uint64_t now,std::unique_ptr<VideoFrame> exclusive);
    FocusTarget& target_;
    TrackingWorker worker_;
    Phase phase_ = Phase::Idle;
    FocusTargetSnapshot requested_;
    VideoFrameSource requested_source_;
    TrackingBinding binding_;
    std::uint64_t generation_ = 0, last_source_sequence_ = 0, last_frame_sequence_ = 0;
    std::shared_ptr<const TrackingAnalyzedResult> preview_;
    std::shared_ptr<const TrackingAcceptedPair> accepted_;
    std::weak_ptr<const TrackingTargetLease> encode_;
    HRESULT last_error_ = S_OK;
};
}
