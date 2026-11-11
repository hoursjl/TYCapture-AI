#include "video_layout.h"
#include <cassert>

int main() {
    auto r = tycapture::fit_video_rect(1000, 1000, 1920, 1080, true);
    assert(r.left == 0 && r.top == 219 && r.right == 1000 && r.bottom == 781);
    r = tycapture::fit_video_rect(1000, 500, 480, 640, true);
    assert(r.left == 312 && r.top == 0 && r.right == 687 && r.bottom == 500);
    r = tycapture::fit_video_rect(1000, 500, 1920, 1080, false);
    assert(r.left == 0 && r.top == 0 && r.right == 1000 && r.bottom == 500);
    r = tycapture::fit_video_rect(320, 240, 0, 0, true);
    assert(r.right == 320 && r.bottom == 240);
    r = tycapture::fit_video_rect(0, 240, 1920, 1080, true);
    assert(r.left == 0 && r.top == 0 && r.right == 0 && r.bottom == 0);
    SIZE size{};
    assert(tycapture::native_preview_client_size(640, 480, 1600, 1000, 820, 132, size));
    assert(size.cx == 820 && size.cy == 612);
    assert(tycapture::native_preview_client_size(1920, 1080, 1904, 1060, 820, 132, size));
    assert(size.cx == 1649 && size.cy == 1060);
    assert(!tycapture::native_preview_client_size(0, 1080, 1904, 1060, 820, 132, size));
    assert(!tycapture::native_preview_client_size(640, 480, 800, 100, 820, 132, size));
}
