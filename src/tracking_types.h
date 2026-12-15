#pragma once
#include "preview.h"
#include <memory>
#include <string>

namespace tycapture {
enum class TrackingState { FixedRoi, Initializing, Tracking, Suspect, Lost, Invalidated };

// Captured once per attempt; motion must not change this identity.
struct TrackingBinding {
    bool split = false;
    std::uint64_t session = 0, target_revision = 0, view_revision = 0;
    long frame_width = 0, frame_height = 0;
    int slot = -1;
    std::wstring source_id;
    std::uint64_t source_session = 0, source_view_revision = 0;
    RECT source_image_rect{}, initial_roi{};
    long source_width = 0, source_height = 0;
};

struct TrackingObservation {
    RECT roi{};
    double score = 0, ncc = 0, gray_stddev = 0;
    bool quality_passed = false;
    std::string reason;
};

// Publish only const frames owned by the worker, with no mutable pixel aliases.
struct TrackingAnalyzedResult {
    std::shared_ptr<const VideoFrame> frame;
    TrackingBinding binding;
    std::uint64_t generation = 0, completed_tick = 0;
    VideoFrameSource source;
    TrackingObservation observation;
};
}
