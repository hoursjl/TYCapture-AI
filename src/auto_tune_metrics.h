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
enum class TuneMode { Generic, TestCard };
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

struct TuneClassification {
    TuneMode mode = TuneMode::Generic;
    std::shared_ptr<const TuneColorMask> mask;
    std::array<double, kTuneBands> coverage{};
    std::array<TuneMetrics, kTuneBands> features{};
    std::array<bool, kTuneBands> matched{};
};

struct TuneReading {
    TuneMetrics overall{};
    std::array<TuneMetrics, kTuneBands> bands{};
};

TuneClassification classify_tune_target(TunePixels pixels, TuneRegion region);
TuneReading measure_tune_target(TunePixels pixels, TuneRegion region, const TuneClassification& classification);
double score_tune_target(const TuneReading& reading, TuneMode mode);
bool summarize_tune_samples(const std::array<TuneReading, 5>& samples, TuneMode mode,
                            TuneReading& representative, double& score);

}
