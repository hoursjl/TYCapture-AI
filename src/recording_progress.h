#pragma once

#include <cstdint>
#include <string>

namespace tycapture {
bool recording_time_reached(std::uint64_t start_ms, std::uint64_t now_ms, unsigned int limit_seconds);
std::wstring format_recording_progress(std::uint64_t elapsed_ms, bool size_known, std::uint64_t bytes);
}
