#include "split_frame_hub.h"
#include <cassert>

int main() {
    tycapture::SplitFrameHub hub;
    tycapture::VideoFrame frame{}, result{};
    frame.width = 1; frame.height = 1; frame.stride = 4; frame.pixels = {1, 2, 3, 0};
    frame.sequence = 1; frame.received_tick = 100; frame.received_utc = 1000;
    assert(hub.start(0) == E_INVALIDARG);
    assert(SUCCEEDED(hub.start(42)));
    assert(hub.copy(42, 100, 50, 0, result) == HRESULT_FROM_WIN32(ERROR_NO_DATA));
    assert(hub.publish(41, frame) == HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH));
    assert(SUCCEEDED(hub.publish(42, frame)));
    assert(SUCCEEDED(hub.copy(42, 110, 50, 0, result)) && result.sequence == 1 && result.pixels == frame.pixels);
    result.pixels[0] = 99;
    assert(SUCCEEDED(hub.copy(42, 110, 50, 0, result)) && result.pixels[0] == 1);
    assert(hub.copy(42, 110, 50, 1, result) == E_PENDING);
    assert(hub.copy(42, 151, 50, 0, result) == HRESULT_FROM_WIN32(ERROR_TIMEOUT));
    assert(hub.publish(42, frame) == HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH));
    frame.sequence = 2; frame.received_tick = 120; frame.received_utc = 1200;
    assert(SUCCEEDED(hub.publish(42, frame)));
    assert(SUCCEEDED(hub.copy(42, 130, 50, 1, result)) && result.sequence == 2);
    hub.stop();
    assert(hub.copy(42, 130, 50, 0, result) == VFW_E_NOT_CONNECTED);
    assert(SUCCEEDED(hub.start(43)));
    assert(hub.copy(42, 130, 50, 0, result) == HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH));
}
