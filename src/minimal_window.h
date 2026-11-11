#pragma once

#include <windows.h>
#include <algorithm>
#include <cmath>
#include <numeric>

namespace tycapture {

// Hit-test invisible resize grips without introducing non-client borders.
inline int minimal_window_hit(const RECT& rect, POINT point, long grip = 7) {
    if (!PtInRect(&rect, point)) return HTNOWHERE;
    const bool left = point.x < rect.left + grip;
    const bool right = point.x >= rect.right - grip;
    const bool top = point.y < rect.top + grip;
    const bool bottom = point.y >= rect.bottom - grip;
    if (top && left) return HTTOPLEFT;
    if (top && right) return HTTOPRIGHT;
    if (bottom && left) return HTBOTTOMLEFT;
    if (bottom && right) return HTBOTTOMRIGHT;
    if (left) return HTLEFT;
    if (right) return HTRIGHT;
    if (top) return HTTOP;
    if (bottom) return HTBOTTOM;
    return HTCAPTION;
}

inline RECT minimal_window_bounds(RECT initial, POINT delta, int hit, bool keep_aspect,
                                  long aspect_w, long aspect_h) {
    if (hit == HTCAPTION) {
        OffsetRect(&initial, delta.x, delta.y);
        return initial;
    }
    const bool left = hit == HTLEFT || hit == HTTOPLEFT || hit == HTBOTTOMLEFT;
    const bool right = hit == HTRIGHT || hit == HTTOPRIGHT || hit == HTBOTTOMRIGHT;
    const bool top = hit == HTTOP || hit == HTTOPLEFT || hit == HTTOPRIGHT;
    const bool bottom = hit == HTBOTTOM || hit == HTBOTTOMLEFT || hit == HTBOTTOMRIGHT;
    if (!left && !right && !top && !bottom) return initial;
    long width = initial.right - initial.left + (right ? delta.x : left ? -delta.x : 0);
    long height = initial.bottom - initial.top + (bottom ? delta.y : top ? -delta.y : 0);
    if (keep_aspect && aspect_w > 0 && aspect_h > 0) {
        const long divisor = std::gcd(aspect_w, aspect_h);
        const long aw = aspect_w / divisor, ah = aspect_h / divisor;
        const bool horizontal = (left || right) && (!(top || bottom) ||
            std::abs(static_cast<double>(delta.x) * ah) >= std::abs(static_cast<double>(delta.y) * aw));
        if (aw <= 32 && ah <= 32) {
            const long minimum = (std::max)((160L + aw - 1) / aw, (90L + ah - 1) / ah);
            const long units = (std::max)(minimum, static_cast<long>(std::llround(
                horizontal ? static_cast<double>(width) / aw : static_cast<double>(height) / ah)));
            width = units * aw;
            height = units * ah;
        } else if (horizontal) {
            // Unusual source ratios must not create hundreds-of-pixels resize steps.
            const long minimum = (std::max)(160L, static_cast<long>(std::ceil(90.0 * aw / ah)));
            width = (std::max)(minimum, width);
            height = static_cast<long>(std::llround(static_cast<double>(width) * ah / aw));
        } else {
            const long minimum = (std::max)(90L, static_cast<long>(std::ceil(160.0 * ah / aw)));
            height = (std::max)(minimum, height);
            width = static_cast<long>(std::llround(static_cast<double>(height) * aw / ah));
        }
    } else {
        width = (std::max)(160L, width);
        height = (std::max)(90L, height);
    }
    RECT result = initial;
    if (left) result.left = initial.right - width;
    else if (right) result.right = initial.left + width;
    else { result.left = initial.left + (initial.right - initial.left - width) / 2; result.right = result.left + width; }
    if (top) result.top = initial.bottom - height;
    else if (bottom) result.bottom = initial.top + height;
    else { result.top = initial.top + (initial.bottom - initial.top - height) / 2; result.bottom = result.top + height; }
    return result;
}

} // namespace tycapture
