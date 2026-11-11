#pragma once

#include <cstdint>
#include <limits>

namespace tycapture {

// Convert the audio graph start tick to the recording's monotonic time units.
inline bool split_audio_graph_origin(std::int64_t recording_origin, std::uint64_t start_tick_ms, std::int64_t& result) {
    if (recording_origin < 0 || start_tick_ms > static_cast<std::uint64_t>((std::numeric_limits<std::int64_t>::max)() / 10000)) return false;
    const auto start = static_cast<std::int64_t>(start_tick_ms * 10000);
    if (start < recording_origin) return false;
    result = start;
    return true;
}

}
