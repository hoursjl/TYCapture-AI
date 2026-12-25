#include "test_card.h"
#include <algorithm>

namespace tycapture {
namespace {
bool usable(const TestCardDisplay& display) {
    return display.bounds.width >= static_cast<int>(kTestCardColors.size()) && display.bounds.height > 0;
}

wchar_t fold_display_name(wchar_t ch) {
    return ch >= L'a' && ch <= L'z' ? ch - (L'a' - L'A') : ch;
}
}

const TestCardDisplay* match_test_card_display(const std::vector<TestCardDisplay>& displays, std::wstring_view name) {
    if (name.empty()) return nullptr;
    for (const auto& display : displays) {
        if (usable(display) && std::equal(name.begin(), name.end(), display.name.begin(), display.name.end(),
            [](wchar_t a, wchar_t b) { return fold_display_name(a) == fold_display_name(b); })) return &display;
    }
    return nullptr;
}

const TestCardDisplay* select_test_card_display(const std::vector<TestCardDisplay>& displays, std::wstring_view name,
                                               const TestCardDisplay* previous) {
    const auto* selected = match_test_card_display(displays, name);
    if (selected && (!previous || (previous->bounds.width == selected->bounds.width &&
                                  previous->bounds.height == selected->bounds.height))) return selected;
    for (const auto& display : displays) {
        if (display.primary && usable(display)) return &display;
    }
    for (const auto& display : displays) {
        if (usable(display)) return &display;
    }
    return nullptr;
}

TestCardRect clamp_test_card_rect(TestCardRect rect, const TestCardDisplay& display) {
    if (!usable(display)) return {};
    rect.width = std::clamp(rect.width, static_cast<int>(kTestCardColors.size()), display.bounds.width);
    rect.height = std::clamp(rect.height, 1, display.bounds.height);
    rect.x = std::clamp(rect.x, 0, display.bounds.width - rect.width);
    rect.y = std::clamp(rect.y, 0, display.bounds.height - rect.height);
    return rect;
}

int test_card_band_edge(int width, std::size_t edge) {
    // Integer boundaries fill the requested width with at most one pixel of difference between bands.
    return static_cast<int>(static_cast<long long>(width) * static_cast<long long>(edge) /
                            static_cast<long long>(kTestCardColors.size()));
}
}
