#include "zoom_ratio.h"
#include <cassert>

int main() {
    double value = 0;
    assert(tycapture::driver_zoom_ratio(140, 100, 400, value) && value > 1.399 && value < 1.401);
    assert(tycapture::driver_zoom_ratio(100, 100, 400, value) && value == 1.0);
    assert(!tycapture::driver_zoom_ratio(100, 0, 400, value));
    assert(!tycapture::driver_zoom_ratio(99, 100, 400, value));
    assert(!tycapture::driver_zoom_ratio(401, 100, 400, value));
    assert(!tycapture::driver_zoom_ratio(100, 200, 100, value));
}
