#include "audio_preroll.h"
#include <limits>

namespace tycapture {
bool trim_audio_preroll(std::int64_t timestamp, std::size_t size, unsigned int sample_rate, unsigned int block_align, AudioPreroll& result) {
    constexpr std::uint64_t ticks_per_second = 10000000;
    if (sample_rate < 8000 || sample_rate > 192000 || !block_align || !size || size % block_align) return false;
    const std::uint64_t frames = size / block_align;
    if (frames > (std::numeric_limits<std::uint64_t>::max)() / ticks_per_second) return false;
    AudioPreroll parsed{0, timestamp};
    if (timestamp < 0) {
        const std::uint64_t negative = static_cast<std::uint64_t>(-(timestamp + 1)) + 1;
        const std::uint64_t seconds = negative / ticks_per_second;
        const std::uint64_t remainder = negative % ticks_per_second;
        if (seconds > frames / sample_rate) { result = {size, 0}; return true; }
        const std::uint64_t whole = seconds * sample_rate;
        const std::uint64_t fraction = (remainder * sample_rate + ticks_per_second - 1) / ticks_per_second;
        if (whole >= frames || fraction >= frames - whole) { result = {size, 0}; return true; }
        const std::uint64_t skip = whole + fraction;
        parsed.skip_bytes = static_cast<std::size_t>(skip * block_align);
        const auto advance = static_cast<std::int64_t>(skip * ticks_per_second / sample_rate);
        parsed.timestamp = timestamp + advance;
        if (parsed.timestamp < 0) parsed.timestamp = 0;
    }
    result = parsed;
    return true;
}
}
