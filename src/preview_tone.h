#pragma once

#include <array>
#include <cmath>

namespace tycapture {

struct PreviewTone {
    static constexpr int min_gamma = 20;
    static constexpr int max_gamma = 100;
    static constexpr int min_white = 20;
    static constexpr int max_white = 100;

    int gamma = max_gamma;
    int white = max_white;

    bool valid() const {
        return gamma >= min_gamma && gamma <= max_gamma && white >= min_white && white <= max_white;
    }

    bool active() const { return gamma != max_gamma || white != max_white; }

    std::array<unsigned char, 256> lookup() const {
        std::array<unsigned char, 256> curve{};
        const double exponent = 100.0 / gamma;
        const double peak = 255.0 * white / 100.0;
        for (size_t i = 0; i < curve.size(); ++i)
            curve[i] = static_cast<unsigned char>(std::lround(peak * std::pow(i / 255.0, exponent)));
        return curve;
    }
};

}
