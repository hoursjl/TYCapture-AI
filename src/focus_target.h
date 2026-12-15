#pragma once
#include <windows.h>
#include <cstdint>
#include <string>
#include "tracking_types.h"

namespace tycapture {
struct FocusTargetSnapshot {
    bool active = false, split = false;
    std::uint64_t session = 0, target_revision = 0, view_revision = 0;
    std::uint64_t selection_sequence = 0, selection_received_utc = 0;
    long frame_width = 0, frame_height = 0;
    RECT roi{};
    int slot = -1;
    std::wstring source_id;
    unsigned int zoom_percent = 100;
    bool mirror = false;
    double focus_x = 0.5, focus_y = 0.5;
    std::string reason;
    TrackingState tracking_state = TrackingState::Invalidated;
    std::uint64_t position_revision = 0, tracking_generation = 0, tracking_sequence = 0;
    std::uint64_t source_sequence = 0, source_received_tick = 0, source_received_utc = 0;
    double tracking_score = 0;
};

// UI-thread ownership keeps selection, invalidation, and frame acquisition ordered.
class FocusTarget {
public:
    const FocusTargetSnapshot& snapshot() const { return state_; }
    HRESULT select(FocusTargetSnapshot selected);
    void invalidate(const char* reason);
    void clear();
    void synchronize(bool split, std::uint64_t session, std::uint64_t geometry);
    HRESULT validate(bool split, std::uint64_t session, std::uint64_t geometry, std::uint64_t revision) const;
    HRESULT begin_tracking(const VideoFrame& frame, std::uint64_t generation, std::uint64_t now, TrackingBinding& binding);
    HRESULT apply_tracking(const TrackingAnalyzedResult& result, std::uint64_t now);
    HRESULT restore_fixed(const TrackingBinding& binding, const char* reason);
    HRESULT stop_tracking(std::uint64_t now);
    void expire(std::uint64_t now);
    // Recheck captured encodes without rejecting ordinary position updates.
    HRESULT validate_tracking(const TrackingBinding& binding, std::uint64_t generation, std::uint64_t now) const;
    HRESULT validate_tracking(const TrackingAnalyzedResult& result, std::uint64_t now, std::uint64_t max_age_ms = 300) const;
    void synchronize_source(const VideoFrameSource& source);
private:
    bool advance_identity();
    bool bound(const TrackingBinding& binding) const;
    bool running_tracking() const;
    void lose(const char* reason);
    FocusTargetSnapshot state_;
    FocusTargetSnapshot original_fixed_;
    TrackingBinding binding_;
    std::uint64_t last_source_sequence_ = 0, last_frame_sequence_ = 0, last_result_tick_ = 0;
    std::uint64_t low_quality_tick_ = 0;
    unsigned int consecutive_good_ = 0;
};
}
