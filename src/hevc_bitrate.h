#pragma once
#include <cstdint>

namespace tycapture {
bool resolve_hevc_bitrate(int width, int height, std::int64_t interval, unsigned int requested_mbps, unsigned int& bitrate);
}
