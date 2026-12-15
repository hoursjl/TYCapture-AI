#include "crosshair.h"

namespace tycapture {
bool draw_composition_grid(HDC dc, const RECT& bounds) {
    const int width = bounds.right - bounds.left, height = bounds.bottom - bounds.top;
    if (!dc || width < 6 || height < 6) return false;
    for (int division = 1; division <= 2; ++division) {
        const int x = bounds.left + width * division / 3;
        const int y = bounds.top + height * division / 3;
        RECT vertical{x - 1, bounds.top, x + 2, bounds.bottom};
        RECT horizontal{bounds.left, y - 1, bounds.right, y + 2};
        if (!FillRect(dc, &vertical, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH))) ||
            !FillRect(dc, &horizontal, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)))) return false;
        vertical.left = x; vertical.right = x + 1;
        horizontal.top = y; horizontal.bottom = y + 1;
        if (!FillRect(dc, &vertical, static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH))) ||
            !FillRect(dc, &horizontal, static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH)))) return false;
    }
    return true;
}
}
