#include "hevc_bitrate.h"
#include <cassert>

int main() {
    unsigned int bitrate = 0;
    assert(tycapture::resolve_hevc_bitrate(1920, 1080, 333333, 0, bitrate));
    assert(bitrate >= 12000000 && bitrate <= 13000000);
    assert(tycapture::resolve_hevc_bitrate(640, 480, 333333, 0, bitrate) && bitrate == 2000000);
    assert(tycapture::resolve_hevc_bitrate(1920, 1080, 333333, 24, bitrate) && bitrate == 24000000);
    assert(tycapture::resolve_hevc_bitrate(1920, 1080, 333333, 100, bitrate) && bitrate == 100000000);
    assert(!tycapture::resolve_hevc_bitrate(1920, 1080, 333333, 101, bitrate));
    assert(!tycapture::resolve_hevc_bitrate(0, 1080, 333333, 0, bitrate));
    assert(!tycapture::resolve_hevc_bitrate(1920, 1080, 0, 0, bitrate));
}
