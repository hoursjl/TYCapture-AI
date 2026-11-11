#include "minimal_window.h"
#include <cassert>

int main() {
    const RECT initial{100, 100, 740, 460};
    assert(tycapture::minimal_window_hit(initial, {101, 101}) == HTTOPLEFT);
    assert(tycapture::minimal_window_hit(initial, {739, 101}) == HTTOPRIGHT);
    assert(tycapture::minimal_window_hit(initial, {101, 459}) == HTBOTTOMLEFT);
    assert(tycapture::minimal_window_hit(initial, {739, 459}) == HTBOTTOMRIGHT);
    assert(tycapture::minimal_window_hit(initial, {101, 280}) == HTLEFT);
    assert(tycapture::minimal_window_hit(initial, {739, 280}) == HTRIGHT);
    assert(tycapture::minimal_window_hit(initial, {420, 101}) == HTTOP);
    assert(tycapture::minimal_window_hit(initial, {420, 459}) == HTBOTTOM);
    assert(tycapture::minimal_window_hit(initial, {420, 280}) == HTCAPTION);
    assert(tycapture::minimal_window_hit(initial, {99, 280}) == HTNOWHERE);
    const RECT unusual{0, 0, 1366, 768};
    auto adjusted = tycapture::minimal_window_bounds(unusual, {200, 0}, HTRIGHT, true, 1366, 768);
    assert(adjusted.right == 1566 && std::abs((adjusted.bottom - adjusted.top) - 1566.0 * 768 / 1366) <= 0.5);
    auto rect = tycapture::minimal_window_bounds(initial, {-300, 60}, HTCAPTION, true, 16, 9);
    assert(rect.left == -200 && rect.top == 160 && rect.right == 440 && rect.bottom == 520);
    rect = tycapture::minimal_window_bounds(initial, {160, 90}, HTBOTTOMRIGHT, true, 16, 9);
    assert(rect.left == 100 && rect.top == 100 && rect.right == 900 && rect.bottom == 550);
    for (int hit : {HTLEFT, HTRIGHT, HTTOP, HTBOTTOM, HTTOPLEFT, HTTOPRIGHT, HTBOTTOMLEFT, HTBOTTOMRIGHT}) {
        rect = tycapture::minimal_window_bounds(initial, {173, -35}, hit, true, 16, 9);
        assert((rect.right - rect.left) * 9 == (rect.bottom - rect.top) * 16);
        assert(rect.right - rect.left >= 160 && rect.bottom - rect.top >= 90);
    }
    rect = tycapture::minimal_window_bounds(initial, {2000, 0}, HTLEFT, false, 16, 9);
    assert(rect.right == 740 && rect.left == 580 && rect.top == 100 && rect.bottom == 460);
    rect = tycapture::minimal_window_bounds(initial, {64, 0}, HTRIGHT, false, 16, 9);
    assert(rect.right == 804 && rect.top == 100 && rect.bottom == 460);
    rect = tycapture::minimal_window_bounds(initial, {0, -1000}, HTBOTTOM, false, 16, 9);
    assert(rect.right == 740 && rect.left == 100 && rect.bottom == 190);
}
