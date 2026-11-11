#include "audio_preroll.h"
#include <cassert>
#include <cstdint>
#include <limits>

int main() {
    tycapture::AudioPreroll result{};
    assert(tycapture::trim_audio_preroll(-100000, 88200, 44100, 4, result));
    assert(result.skip_bytes == 1764 && result.timestamp == 0);
    assert(tycapture::trim_audio_preroll(-1, 88200, 44100, 4, result));
    assert(result.skip_bytes == 4 && result.timestamp == 225);
    assert(tycapture::trim_audio_preroll(-6000000, 88200, 44100, 4, result));
    assert(result.skip_bytes == 88200);
    assert(tycapture::trim_audio_preroll((std::numeric_limits<std::int64_t>::min)(), 88200, 44100, 4, result));
    assert(result.skip_bytes == 88200);
    assert(tycapture::trim_audio_preroll(1234, 88200, 44100, 4, result));
    assert(result.skip_bytes == 0 && result.timestamp == 1234);
    assert(!tycapture::trim_audio_preroll(-1, 88201, 44100, 4, result));
    assert(!tycapture::trim_audio_preroll(-1, 88200, 0, 4, result));
    assert(!tycapture::trim_audio_preroll(-1, 88200, 7999, 4, result));
    assert(!tycapture::trim_audio_preroll(-1, 88200, 44100, 0, result));
}
