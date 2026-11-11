#include "recording_progress.h"
#include <cwchar>

namespace tycapture {
bool recording_time_reached(std::uint64_t start_ms, std::uint64_t now_ms, unsigned int limit_seconds) {
    return limit_seconds != 0 && now_ms >= start_ms && now_ms - start_ms >= static_cast<std::uint64_t>(limit_seconds) * 1000;
}

std::wstring format_recording_progress(std::uint64_t elapsed_ms, bool size_known, std::uint64_t bytes) {
    const std::uint64_t seconds = elapsed_ms / 1000;
    wchar_t time[64]{};
    swprintf_s(time, L"REC %02llu:%02llu:%02llu", seconds / 3600, (seconds / 60) % 60, seconds % 60);
    if (!size_known) return std::wstring(time) + L" | size unavailable";
    constexpr std::uint64_t mib = 1024 * 1024;
    wchar_t size[64]{};
    swprintf_s(size, L" | %llu.%llu MiB", bytes / mib, (bytes % mib) * 10 / mib);
    return std::wstring(time) + size;
}
}
