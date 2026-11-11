#include "frame_zoom.h"
#include <cassert>

namespace {
// Build a top-down or bottom-up RGB24 frame whose blue channel stores y * width + x.
tycapture::VideoFrame make_frame(int width, int height, bool bottom_up) {
    tycapture::VideoFrame frame{};
    frame.width = width;
    frame.height = height;
    frame.stride = (width * 3 + 3) & ~3;
    frame.bottom_up = bottom_up;
    frame.pixels.resize(static_cast<size_t>(frame.stride) * height);
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
            frame.pixels[static_cast<size_t>(y) * frame.stride + x * 3] =
                static_cast<unsigned char>(y * width + x);
    return frame;
}

unsigned char at(const tycapture::VideoFrame& frame, int x, int y) {
    return frame.pixels[static_cast<size_t>(y) * frame.stride + x * 3];
}
}

int main() {
    // 6x6 at 200% crops a 3x3 window; span is 3 pixels on each axis.
    {
        tycapture::VideoFrame top_left = make_frame(6, 6, false);
        assert(SUCCEEDED(tycapture::zoom_frame(top_left, 200, 0.0, 0.0)));
        assert(at(top_left, 0, 0) == 0);    // source (0,0)
        assert(at(top_left, 5, 5) == 14);   // source (2,2)

        tycapture::VideoFrame bottom_right = make_frame(6, 6, false);
        assert(SUCCEEDED(tycapture::zoom_frame(bottom_right, 200, 1.0, 1.0)));
        assert(at(bottom_right, 0, 0) == 21);  // source (3,3)
        assert(at(bottom_right, 5, 5) == 35);  // source (5,5)

        tycapture::VideoFrame center = make_frame(6, 6, false);
        assert(SUCCEEDED(tycapture::zoom_frame(center, 200, 0.5, 0.5)));
        assert(at(center, 0, 0) == 7);  // source (1,1)

        // Out-of-range focus falls back to the centered crop.
        tycapture::VideoFrame invalid = make_frame(6, 6, false);
        assert(SUCCEEDED(tycapture::zoom_frame(invalid, 200, 2.0, -1.0)));
        assert(at(invalid, 0, 0) == 7);

        // Default arguments reproduce the centered crop.
        tycapture::VideoFrame def = make_frame(6, 6, false);
        assert(SUCCEEDED(tycapture::zoom_frame(def, 200)));
        assert(at(def, 0, 0) == at(center, 0, 0));

        // 100% leaves the frame untouched regardless of focus.
        tycapture::VideoFrame identity = make_frame(6, 6, false);
        assert(SUCCEEDED(tycapture::zoom_frame(identity, 100, 0.0, 0.0)));
        assert(at(identity, 0, 0) == 0 && at(identity, 5, 5) == 35);
    }

    // Odd height: focus 0.5 must stay byte-identical to the legacy integer center crop
    // (top = (5 - 2) / 2 = 1), not a rounded 2.
    {
        tycapture::VideoFrame odd = make_frame(4, 5, false);
        assert(SUCCEEDED(tycapture::zoom_frame(odd, 200, 0.5, 0.5)));
        assert(at(odd, 0, 0) == 5);  // source (1,1)
    }

    // Bottom-up frames honor the horizontal focus through the row flip.
    {
        tycapture::VideoFrame left = make_frame(6, 6, true);
        assert(SUCCEEDED(tycapture::zoom_frame(left, 200, 0.0, 0.0)));
        // first_row = 6 - 0 - 3 = 3, source column 0.
        assert(at(left, 0, 0) == 18);  // buffer row 3, col 0

        tycapture::VideoFrame right = make_frame(6, 6, true);
        assert(SUCCEEDED(tycapture::zoom_frame(right, 200, 1.0, 0.0)));
        // first_row = 3, source column 3.
        assert(at(right, 0, 0) == 21);  // buffer row 3, col 3
    }
    return 0;
}
