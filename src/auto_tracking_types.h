#pragma once
#include "preview.h"
namespace tycapture {
enum class AutoTrackState { Visible, Searching };
// source retains the exact accepted source frame, never a newer composite clock.
struct AutoTrackSnapshot {
    std::uint64_t track_id = 0, mode_generation = 0;
    int class_id = -1;
    std::uint64_t class_ordinal = 0;
    AutoTrackState state = AutoTrackState::Searching;
    RECT roi{};
    VideoFrameSource source;
    long frame_width = 0, frame_height = 0;
    // A lease checks visibility_revision as well as identity and source geometry.
    std::uint64_t position_revision = 0, visibility_revision = 0, last_seen_tick = 0;
};
}


