#include "test_card.h"
#include <algorithm>
#include <cassert>
#include <limits>

using namespace tycapture;

int main() {
    const TestCardSettings defaults;
    assert(defaults.display.empty() && defaults.rect.x == 0 && defaults.rect.y == 0);
    assert(defaults.rect.width == 512 && defaults.rect.height == 128);

    const std::vector<TestCardDisplay> displays{
        {L"DISPLAY2", {-1280, -100, 1280, 720}, false},
        {L"DISPLAY1", {0, 0, 1920, 1080}, true},
        {L"DISPLAY3", {1920, 0, 0, 0}, false}
    };
    assert(select_test_card_display(displays, L"") == &displays[1]);
    assert(select_test_card_display(displays, L"display2") == &displays[0]);
    assert(select_test_card_display(displays, L"DISPLAY22") == &displays[1]);
    assert(select_test_card_display(displays, L"DISPLAY3") == &displays[1]);
    assert(!select_test_card_display({}, L"DISPLAY2"));

    const std::vector<TestCardDisplay> primary_only{displays[1]};
    assert(select_test_card_display(primary_only, L"DISPLAY2", &displays[0]) == &primary_only[0]);
    auto changed = displays;
    changed[0].bounds.width = 1024;
    assert(select_test_card_display(changed, L"DISPLAY2", &displays[0]) == &changed[1]);
    changed[0] = displays[0];
    changed[0].bounds.y = 100;
    assert(select_test_card_display(changed, L"DISPLAY2", &displays[0]) == &changed[0]);

    auto rect = clamp_test_card_rect(defaults.rect, displays[0]);
    assert(rect.x == 0 && rect.y == 0 && rect.width == 512 && rect.height == 128);
    rect = clamp_test_card_rect({-1, 700, 2000, 256}, displays[0]);
    assert(rect.x == 0 && rect.y == 464 && rect.width == 1280 && rect.height == 256);
    rect = clamp_test_card_rect({99999, 99999, -5, 0}, displays[0]);
    assert(rect.x == 1275 && rect.y == 719 && rect.width == 5 && rect.height == 1);
    const int max = (std::numeric_limits<int>::max)();
    rect = clamp_test_card_rect({max, max, max, max}, displays[1]);
    assert(rect.x == 0 && rect.y == 0 && rect.width == 1920 && rect.height == 1080);
    assert(clamp_test_card_rect(defaults.rect, displays[2]).width == 0);

    for (const int width : {5, 6, 512, 1000, max}) {
        int narrowest = width, widest = 0;
        assert(test_card_band_edge(width, 0) == 0 && test_card_band_edge(width, kTestCardColors.size()) == width);
        for (std::size_t i = 0; i < kTestCardColors.size(); ++i) {
            const int pixels = test_card_band_edge(width, i + 1) - test_card_band_edge(width, i);
            narrowest = std::min(narrowest, pixels);
            widest = std::max(widest, pixels);
        }
        assert(narrowest > 0 && widest - narrowest <= 1);
    }
    const unsigned int packed[] = {0xffffff, 0xff0000, 0x00ff00, 0x0000ff, 0};
    for (std::size_t i = 0; i < kTestCardColors.size(); ++i) {
        const auto color = kTestCardColors[i];
        assert((static_cast<unsigned int>(color.red) << 16 | color.green << 8 | color.blue) == packed[i]);
    }
}
