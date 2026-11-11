#include "split_audio_clock.h"
#include <cassert>
#include <limits>

int main() {
    std::int64_t origin = -1;
    assert(tycapture::split_audio_graph_origin(1000000, 164, origin) && origin == 1640000);
    assert(tycapture::split_audio_graph_origin(1000000, 100, origin) && origin == 1000000);
    assert(!tycapture::split_audio_graph_origin(1000000, 99, origin));
    assert(!tycapture::split_audio_graph_origin(-1, 100, origin));
    assert(!tycapture::split_audio_graph_origin(0, (std::numeric_limits<std::uint64_t>::max)(), origin));
}
