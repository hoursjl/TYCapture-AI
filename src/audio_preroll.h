#pragma once
#include <cstddef>
#include <cstdint>

namespace tycapture {
struct AudioPreroll {
    std::size_t skip_bytes = 0;
    std::int64_t timestamp = 0;
};
bool trim_audio_preroll(std::int64_t timestamp, std::size_t size, unsigned int sample_rate, unsigned int block_align, AudioPreroll& result);
}
