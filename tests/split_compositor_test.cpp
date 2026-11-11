#include "split_compositor.h"
#include <cassert>
#include <vector>

int main() {
    tycapture::VideoFrame red{};
    red.width = 2; red.height = 2; red.stride = 8; red.bottom_up = false;
    red.pixels = {0,0,255, 0,0,255, 0,0, 0,0,255, 0,0,255, 0,0};
    tycapture::VideoFrame blue{};
    blue.width = 2; blue.height = 2; blue.stride = 8; blue.bottom_up = true;
    blue.pixels = {255,0,0, 255,0,0, 0,0, 0,255,0, 0,255,0, 0,0};
    tycapture::VideoFrame output;
    const std::vector<const tycapture::VideoFrame*> frames{&red, &blue};
    assert(SUCCEEDED(tycapture::compose_split_frame(frames, 2, 8, 4, output)));
    assert(output.width == 8 && output.height == 4 && output.stride == 24 && !output.bottom_up);
    auto pixel = [&](int x, int y, int component) { return output.pixels[static_cast<size_t>(y) * output.stride + x * 3 + component]; };
    assert(pixel(0, 0, 2) == 255 && pixel(3, 3, 2) == 255);
    assert(pixel(4, 0, 1) == 255 && pixel(4, 3, 0) == 255);
    assert(SUCCEEDED(tycapture::compose_split_frame({&red, nullptr, nullptr, &blue}, 4, 8, 8, output)));
    assert(pixel(0, 0, 2) == 255 && pixel(4, 0, 0) == 0 && pixel(0, 4, 2) == 0);
    assert(pixel(4, 4, 1) == 255 && pixel(4, 7, 0) == 255);
    assert(SUCCEEDED(tycapture::compose_split_frame({&red, &red, &red, &red}, 4, 7, 7, output)));
    assert(output.stride == 24 && pixel(0, 0, 2) == 255 && pixel(6, 6, 2) == 255);
    tycapture::VideoFrame wide{};
    wide.width = 2; wide.height = 1; wide.stride = 8; wide.pixels = {0,0,255, 0,0,255, 0,0};
    assert(SUCCEEDED(tycapture::compose_split_frame({&wide}, 1, 4, 4, output)));
    assert(pixel(0, 0, 2) == 0 && pixel(0, 1, 2) == 255 && pixel(0, 3, 2) == 0);
    const auto saved = output.pixels;
    wide.pixels.pop_back();
    assert(FAILED(tycapture::compose_split_frame({&wide}, 1, 4, 4, output)) && output.pixels == saved);
    assert(FAILED(tycapture::compose_split_frame(frames, 4, 8, 8, output)) && output.pixels == saved);
    assert(FAILED(tycapture::compose_split_frame(frames, 2, 0, 8, output)) && output.pixels == saved);
    assert(FAILED(tycapture::compose_split_frame(frames, 3, 8, 8, output)) && output.pixels == saved);
    assert(FAILED(tycapture::compose_split_frame(frames, 2, 16384, 16384, output)) && output.pixels == saved);
    red.stride = 5;
    assert(FAILED(tycapture::compose_split_frame(frames, 2, 8, 4, output)) && output.pixels == saved);
}
