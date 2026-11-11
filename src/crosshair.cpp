#include "crosshair.h"

namespace tycapture {
bool draw_crosshair(HDC dc, const RECT& bounds) {
    if (!dc || bounds.right - bounds.left < 3 || bounds.bottom - bounds.top < 3) return false;
    const int x = bounds.left + (bounds.right - bounds.left) / 2;
    const int y = bounds.top + (bounds.bottom - bounds.top) / 2;
    RECT vertical{x - 1, bounds.top, x + 2, bounds.bottom};
    RECT horizontal{bounds.left, y - 1, bounds.right, y + 2};
    if (!FillRect(dc, &vertical, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH))) ||
        !FillRect(dc, &horizontal, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)))) return false;
    vertical.left = x; vertical.right = x + 1;
    horizontal.top = y; horizontal.bottom = y + 1;
    return FillRect(dc, &vertical, static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH))) &&
        FillRect(dc, &horizontal, static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH)));
}
}
