#include "hevc_bitrate.h"
#include <algorithm>

namespace tycapture {
bool resolve_hevc_bitrate(int width, int height, std::int64_t interval, unsigned int requested_mbps, unsigned int& bitrate) {
    if (width <= 0 || height <= 0 || width > 8192 || height > 8192 || interval <= 0 || requested_mbps > 100) return false;
    if (requested_mbps) { bitrate = requested_mbps * 1000000; return true; }
    const std::uint64_t estimate = static_cast<std::uint64_t>(width) * height * 2000000 / static_cast<std::uint64_t>(interval);
    bitrate = static_cast<unsigned int>((std::max)(std::uint64_t{2000000}, (std::min)(std::uint64_t{40000000}, estimate)));
    return true;
}
}
