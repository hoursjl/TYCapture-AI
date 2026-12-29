#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

namespace tycapture {

struct TuneRegion { int x, y, width, height; };
struct TunePixels {
    const std::uint8_t* data = nullptr;
    std::size_t size = 0, stride = 0;
    int width = 0, height = 0;
};
enum class TuneMode { Generic, TestCard, LedScreen };
inline constexpr std::size_t kLedSamples = 12;
inline constexpr std::size_t kTuneBands = 5;

struct TuneMetrics {
    bool present = false;
    std::array<double, 3> mean_bgr{}, peak_bgr{}, clipped_bgr{};
    double peak = 0, peak999 = 0, clipped = 0, clipped_white = 0;
    double mean_luma = 0, luma01 = 0, luma99 = 0;
    double modulation = 1, local_contrast = 0, bright_saturation = 0;
    double purity = 0, white_balance = 0;
};

struct TuneColorMask {
    TuneRegion region{};
    // 0 through 4 identify stable colors. Other values are excluded.
    std::vector<std::uint8_t> labels;
};

struct LedScreenLayout {
    TuneRegion region{}, white{}, green{}, black{};
    // Fixed baseline point pairs and white/black boundary samples.
    std::vector<std::array<int, 4>> dots, edges;
};

struct LedReading {
    double clipping = 0, dot = 0, white = 0, green = 0, green_signal = 0, green_share = 0;
    double color = 0, edge = 0, black = 0, separation = 0;
};

struct TuneClassification {
    TuneMode mode = TuneMode::Generic;
    std::shared_ptr<const TuneColorMask> mask;
    std::shared_ptr<const LedScreenLayout> led;
    std::array<double, kTuneBands> coverage{};
    std::array<TuneMetrics, kTuneBands> features{};
    std::array<bool, kTuneBands> matched{};
};

struct TuneReading {
    TuneMetrics overall{};
    std::array<TuneMetrics, kTuneBands> bands{};
    LedReading led{};
};

TuneClassification classify_tune_target(TunePixels pixels, TuneRegion region);
TuneReading measure_tune_target(TunePixels pixels, TuneRegion region, const TuneClassification& classification);
TuneReading summarize_led_samples(const std::array<TuneReading, kLedSamples>& samples);
bool accept_led_candidate(const std::array<TuneReading, kLedSamples>& samples,
                          const std::array<TuneReading, kLedSamples>& baseline);
double score_tune_target(const TuneReading& reading, TuneMode mode);
bool summarize_tune_samples(const std::array<TuneReading, 5>& samples, TuneMode mode,
                            TuneReading& representative, double& score);

}
