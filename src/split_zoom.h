#pragma once
#include <windows.h>
#include <algorithm>
namespace tycapture {
inline RECT split_cell_rect(const RECT& bounds, unsigned int slots, int slot) {
    if ((slots != 1 && slots != 2 && slots != 4) || slot < 0 || static_cast<unsigned int>(slot) >= slots ||
        bounds.right <= bounds.left || bounds.bottom <= bounds.top) return bounds;
    const long width = bounds.right - bounds.left;
    const long height = bounds.bottom - bounds.top;
    if (slots == 1) return bounds;
    const long half_width = width / 2;
    if (slots == 2) {
        RECT cell = bounds;
        if (slot == 0) cell.right = bounds.left + half_width;
        else cell.left = bounds.left + half_width;
        return cell;
    }
    const long half_height = height / 2;
    const int col = slot % 2;
    const int row = slot / 2;
    RECT cell{};
    cell.left = bounds.left + (col ? half_width : 0);
    cell.right = col ? bounds.right : bounds.left + half_width;
    cell.top = bounds.top + (row ? half_height : 0);
    cell.bottom = row ? bounds.bottom : bounds.top + half_height;
    return cell;
}
// Map the visible composite cell to its source slot.
inline int split_slot_at(const RECT& bounds, unsigned int slots, int x, int y) {
    if ((slots != 1 && slots != 2 && slots != 4) || bounds.right <= bounds.left || bounds.bottom <= bounds.top ||
        x < bounds.left || x >= bounds.right || y < bounds.top || y >= bounds.bottom) return -1;
    const long long width = static_cast<long long>(bounds.right) - bounds.left;
    const long long height = static_cast<long long>(bounds.bottom) - bounds.top;
    const int col = slots == 1 ? 0 : static_cast<int>(static_cast<long long>(x) - bounds.left >= width / 2);
    const int row = slots == 4 ? static_cast<int>(static_cast<long long>(y) - bounds.top >= height / 2) : 0;
    return row * 2 + col;
}
inline unsigned int split_zoom_step(unsigned int value, int direction) {
    const int current = static_cast<int>((std::max)(100u, (std::min)(400u, value)));
    return static_cast<unsigned int>((std::max)(100, (std::min)(400, current + (direction > 0 ? 25 : direction < 0 ? -25 : 0))));
}
}
