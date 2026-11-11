#include "recording_queue_limits.h"
#include <cassert>
#include <cstdint>

int main() {
    tycapture::RecordingQueueLimits limits{};
    assert(tycapture::recording_queue_limits(1920, 1080, 333333, limits));
    assert(limits.max_bytes >= 61ULL * 1920 * 1080 * 3 && limits.max_bytes <= 384ULL * 1024 * 1024);
    assert(limits.max_samples >= 64 && limits.max_samples <= 512);
    assert(tycapture::recording_queue_limits(640, 480, 333333, limits));
    assert(limits.max_bytes >= 128ULL * 1024 * 1024);
    assert(tycapture::recording_queue_limits(7680, 4320, 333333, limits));
    assert(limits.max_bytes == 384ULL * 1024 * 1024);
    assert(tycapture::recording_queue_limits(8192, 8192, 1, limits));
    assert(limits.max_bytes == 384ULL * 1024 * 1024 && limits.max_samples <= 512);
    assert(!tycapture::recording_queue_limits(0, 1080, 333333, limits));
    assert(!tycapture::recording_queue_limits(8193, 1080, 333333, limits));
    assert(!tycapture::recording_queue_limits(1920, 1080, 0, limits));
}
