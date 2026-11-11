#include "frame_zoom.h"
#include <cassert>

int main() {
    tycapture::VideoFrame frame{};
    frame.width = 4; frame.height = 4; frame.stride = 12;
    frame.pixels.resize(48);
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 4; ++x)
            frame.pixels[y * 12 + x * 3] = static_cast<unsigned char>(y * 4 + x);
    assert(SUCCEEDED(tycapture::zoom_frame(frame, 200)));
    assert(frame.width == 4 && frame.height == 4);
    assert(frame.pixels[0] == 5 && frame.pixels[9] == 6);
    assert(frame.pixels[36] == 9 && frame.pixels[45] == 10);
    frame.height = 5; frame.bottom_up = true; frame.pixels.resize(60);
    for (int y = 0; y < 5; ++y)
        for (int x = 0; x < 4; ++x)
            frame.pixels[y * 12 + x * 3] = static_cast<unsigned char>(y * 4 + x);
    assert(SUCCEEDED(tycapture::zoom_frame(frame, 200)));
    assert(frame.pixels[0] == 9 && frame.pixels[48] == 13);
    frame.pixels.clear();
    assert(FAILED(tycapture::zoom_frame(frame, 200)));
}
