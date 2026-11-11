#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace tycapture {
struct RecordingQueueLimits {
    std::size_t max_samples = 0;
    std::size_t max_bytes = 0;
};

inline bool recording_queue_limits(int width, int height, std::int64_t interval, RecordingQueueLimits& result) {
    if (width <= 0 || height <= 0 || width > 8192 || height > 8192 || interval <= 0) return false;
    constexpr std::uint64_t minimum = 128ULL * 1024 * 1024;
    constexpr std::uint64_t maximum = 384ULL * 1024 * 1024;
    constexpr std::uint64_t audio_reserve = 8ULL * 1024 * 1024;
    const std::uint64_t stride = (static_cast<std::uint64_t>(width) * 3 + 3) & ~std::uint64_t{3};
    const std::uint64_t frame_size = stride * static_cast<std::uint64_t>(height);
    const std::uint64_t frames = 1 + 19999999ULL / static_cast<std::uint64_t>(interval);
    const std::uint64_t target = frames > (maximum - audio_reserve) / frame_size
        ? maximum : frames * frame_size + audio_reserve;
    result = {512, static_cast<std::size_t>((std::max)(minimum, target))};
    return true;
}
}
