#include "frame_buffer.h"
#include <cassert>

int main() {
    tycapture::FrameBuffer buffer;
    tycapture::CapturedFrame frame;
    assert(buffer.copy(1000, 200, frame) == HRESULT_FROM_WIN32(ERROR_NO_DATA));
    const unsigned char first[] = {1, 2, 3};
    assert(buffer.store(first, sizeof(first), 1000, 1234));
    assert(SUCCEEDED(buffer.copy(1100, 200, frame)));
    assert(frame.sequence == 1 && frame.received_tick == 1000 && frame.received_utc == 1234);
    assert(frame.pixels.size() == 3 && frame.pixels[1] == 2);
    assert(buffer.copy(1100, 200, frame, 1) == E_PENDING);
    assert(buffer.copy(1201, 200, frame) == HRESULT_FROM_WIN32(ERROR_TIMEOUT));
    assert(frame.sequence == 1 && frame.pixels[1] == 2);
    assert(buffer.copy(999, 200, frame) == HRESULT_FROM_WIN32(ERROR_TIMEOUT));
    const unsigned char second[] = {8, 9};
    assert(buffer.store(second, sizeof(second), 1300, 1235));
    assert(SUCCEEDED(buffer.copy(1300, 200, frame)));
    assert(frame.sequence == 2 && frame.pixels.size() == 2 && frame.pixels[0] == 8);
    assert(SUCCEEDED(buffer.copy(1300, 200, frame, 1)) && frame.sequence == 2);
    assert(!buffer.store(nullptr, 3, 1400, 1236));
    assert(!buffer.store(second, 0, 1400, 1236));
    assert(SUCCEEDED(buffer.copy(1300, 200, frame)) && frame.sequence == 2);
    buffer.clear();
    assert(buffer.copy(1300, 200, frame) == HRESULT_FROM_WIN32(ERROR_NO_DATA));
    assert(buffer.store(first, sizeof(first), 1400, 1236));
    assert(SUCCEEDED(buffer.copy(1400, 200, frame)) && frame.sequence == 3);
}
