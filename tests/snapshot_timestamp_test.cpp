#include "snapshot_timestamp.h"
#include <algorithm>
#include <cassert>

int main() {
    SYSTEMTIME time{}; time.wYear = 2026; time.wMonth = 11; time.wDay = 7; time.wHour = 12;
    FILETIME filetime{}; assert(SystemTimeToFileTime(&time, &filetime));
    ULARGE_INTEGER timestamp{}; timestamp.LowPart = filetime.dwLowDateTime; timestamp.HighPart = filetime.dwHighDateTime;
    tycapture::VideoFrame top{}; top.width = 320; top.height = 240; top.stride = 960; top.received_utc = timestamp.QuadPart;
    top.pixels.assign(static_cast<size_t>(top.stride) * top.height, 70);
    auto bottom = top; bottom.bottom_up = true;
    assert(SUCCEEDED(tycapture::stamp_snapshot_time(top)));
    assert(SUCCEEDED(tycapture::stamp_snapshot_time(bottom)));
    assert(std::any_of(top.pixels.begin(), top.pixels.end(), [](unsigned char byte) { return byte != 70; }));
    for (long y = 0; y < top.height; ++y)
        assert(std::equal(top.pixels.begin() + y * top.stride, top.pixels.begin() + (y + 1) * top.stride,
                          bottom.pixels.begin() + (bottom.height - y - 1) * bottom.stride));
    assert(std::all_of(top.pixels.begin(), top.pixels.begin() + top.stride * 100, [](unsigned char byte) { return byte == 70; }));
    auto invalid = top; invalid.pixels.resize(12);
    const auto before = invalid.pixels;
    assert(FAILED(tycapture::stamp_snapshot_time(invalid)) && invalid.pixels == before);
    invalid = top; invalid.received_utc = 0;
    assert(FAILED(tycapture::stamp_snapshot_time(invalid)));
}
