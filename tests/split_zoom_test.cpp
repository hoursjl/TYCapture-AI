#include "split_zoom.h"
#include <cassert>
int main() {
    RECT bounds{0, 0, 800, 600};
    assert(tycapture::split_slot_at(bounds, 2, 0, 0) == 0);
    assert(tycapture::split_slot_at(bounds, 2, 400, 599) == 1);
    assert(tycapture::split_slot_at(bounds, 4, 399, 299) == 0);
    assert(tycapture::split_slot_at(bounds, 4, 400, 299) == 1);
    assert(tycapture::split_slot_at(bounds, 4, 399, 300) == 2);
    assert(tycapture::split_slot_at(bounds, 4, 799, 599) == 3);
    assert(tycapture::split_slot_at(bounds, 4, 800, 10) == -1);
    assert(tycapture::split_slot_at(bounds, 3, 10, 10) == -1);
    RECT odd{0, 0, 7, 7};
    assert(tycapture::split_slot_at(odd, 4, 3, 3) == 3);
    assert(tycapture::split_zoom_step(100, -1) == 100);
    assert(tycapture::split_zoom_step(100, 1) == 125);
    assert(tycapture::split_zoom_step(400, 1) == 400);
    assert(tycapture::split_zoom_step(200, 0) == 200);
}
