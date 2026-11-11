#include "frame_callback.h"
#include <cassert>

int main() {
    auto* callback = new tycapture::FrameCallback(true);
    BYTE values[9]{};
    for (int i = 0; i < 9; ++i) { values[i] = static_cast<BYTE>(i); assert(callback->BufferCB(0, &values[i], 1) == S_OK); }
    tycapture::CapturedFrame frame;
    for (int i = 0; i < 8; ++i) {
        assert(callback->pop_event(frame) == S_OK);
        assert(frame.sequence == static_cast<std::uint64_t>(i + 1) && frame.pixels.size() == 1 && frame.pixels[0] == i);
    }
    assert(callback->pop_event(frame) == HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER));
    callback->Release();
}
