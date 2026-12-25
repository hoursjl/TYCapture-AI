#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace tycapture {
struct TestCardRect {
    int x;
    int y;
    int width;
    int height;
};

struct TestCardDisplay {
    std::wstring name;
    TestCardRect bounds;
    bool primary;
};

struct TestCardSettings {
    std::wstring display;
    TestCardRect rect{0, 0, 512, 128};
};

struct TestCardColor { std::uint8_t red, green, blue; };
inline constexpr std::array<TestCardColor, 5> kTestCardColors{{
    {255, 255, 255}, {255, 0, 0}, {0, 255, 0}, {0, 0, 255}, {0, 0, 0}
}};

const TestCardDisplay* match_test_card_display(const std::vector<TestCardDisplay>& displays, std::wstring_view name);
const TestCardDisplay* select_test_card_display(const std::vector<TestCardDisplay>& displays, std::wstring_view name,
                                               const TestCardDisplay* previous = nullptr);
TestCardRect clamp_test_card_rect(TestCardRect rect, const TestCardDisplay& display);
int test_card_band_edge(int width, std::size_t edge);
}
