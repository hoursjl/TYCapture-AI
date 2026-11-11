#include "recording_progress.h"
#include <cassert>

int main() {
    assert(!tycapture::recording_time_reached(1000, 2999, 2));
    assert(tycapture::recording_time_reached(1000, 3000, 2));
    assert(!tycapture::recording_time_reached(1000, 900, 2));
    assert(!tycapture::recording_time_reached(1000, 9999999, 0));
    assert(tycapture::format_recording_progress(3661000, true, 1572864) == L"REC 01:01:01 | 1.5 MiB");
    assert(tycapture::format_recording_progress(0, false, 0) == L"REC 00:00:00 | size unavailable");
}
