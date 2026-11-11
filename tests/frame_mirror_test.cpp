#include "frame_mirror.h"
#include <cassert>

int main() {
    tycapture::VideoFrame frame{};
    frame.width = 3; frame.height = 2; frame.stride = 12;
    frame.pixels = {1,2,3,4,5,6,7,8,9,90,91,92, 11,12,13,14,15,16,17,18,19,93,94,95};
    const auto original = frame.pixels;
    assert(SUCCEEDED(tycapture::mirror_frame_horizontal(frame)));
    assert(frame.pixels[0] == 7 && frame.pixels[3] == 4 && frame.pixels[6] == 1);
    assert(frame.pixels[12] == 17 && frame.pixels[18] == 11);
    assert(frame.pixels[9] == 90 && frame.pixels[23] == 95);
    frame.bottom_up = true;
    assert(SUCCEEDED(tycapture::mirror_frame_horizontal(frame)) && frame.pixels == original);
    frame.pixels.pop_back();
    assert(FAILED(tycapture::mirror_frame_horizontal(frame)));
}
