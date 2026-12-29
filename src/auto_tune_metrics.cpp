#include "auto_tune_metrics.h"
#include <algorithm>
#include <cmath>
#include <numeric>

namespace tycapture {
namespace {
using Count = std::uint64_t;
using Histogram = std::array<Count, 256>;
constexpr std::array<int, 5> main_channel{{-1, 2, 1, 0, -1}};

int percentile(const Histogram& histogram, Count count, double fraction) {
    const auto rank = static_cast<Count>(std::ceil(fraction * count));
    Count cumulative = 0;
    for (int i = 0; i < 256; ++i) {
        cumulative += histogram[i];
        if (cumulative >= rank) return i;
    }
    return 255;
}

int luma(const std::uint8_t* bgr) { return (29*bgr[0] + 150*bgr[1] + 77*bgr[2] + 128) >> 8; }

bool valid(TunePixels pixels, TuneRegion area) {
    return pixels.data && pixels.width > 0 && pixels.height > 0 &&
        pixels.stride >= static_cast<std::size_t>(pixels.width) * 3 &&
        static_cast<std::size_t>(pixels.height) <= pixels.size / pixels.stride &&
        area.x >= 0 && area.y >= 0 && area.width > 0 && area.height > 0 &&
        area.width <= pixels.width - area.x && area.height <= pixels.height - area.y;
}

struct Accumulator {
    Histogram luminance{}, brightest{}, edges{};
    std::array<Histogram, 3> channels{};
    std::array<Count, 3> sum{}, clipping{};
    std::array<double, 256> saturation{};
    Count count = 0, white = 0, any = 0, edge_count = 0, light_total = 0;

    void add(const std::uint8_t* pixel) {
        ++count;
        const auto max = (std::max)({pixel[0], pixel[1], pixel[2]});
        const auto min = (std::min)({pixel[0], pixel[1], pixel[2]});
        for (int c = 0; c < 3; ++c) {
            ++channels[c][pixel[c]];
            sum[c] += pixel[c];
            clipping[c] += pixel[c] >= 250;
        }
        white += min >= 250;
        any += max >= 250;
        const auto light = luma(pixel);
        ++luminance[light];
        ++brightest[max];
        light_total += light;
    }

    void add_generic(const std::uint8_t* pixel, const std::uint8_t* left, const std::uint8_t* above) {
        add(pixel);
        const auto max = (std::max)({pixel[0], pixel[1], pixel[2]});
        const auto min = (std::min)({pixel[0], pixel[1], pixel[2]});
        const auto light = luma(pixel);
        if (max) saturation[light] += static_cast<double>(max-min)/max;
        if (left) { ++edges[std::abs(light-luma(left))]; ++edge_count; }
        if (above) { ++edges[std::abs(light-luma(above))]; ++edge_count; }
    }

    TuneMetrics finish(int channel, bool generic) const {
        TuneMetrics result;
        if (!count) return result;
        for (int c = 0; c < 3; ++c) {
            result.mean_bgr[c] = static_cast<double>(sum[c])/count;
            result.peak_bgr[c] = percentile(channels[c], count, 0.99);
            result.clipped_bgr[c] = static_cast<double>(clipping[c])/count;
        }
        result.present = true;
        result.peak = percentile(brightest, count, 0.99);
        result.peak999 = percentile(brightest, count, 0.999);
        result.clipped = static_cast<double>(any)/count;
        result.clipped_white = static_cast<double>(white)/count;
        result.mean_luma = static_cast<double>(light_total)/count;
        result.luma01 = percentile(luminance, count, 0.01);
        result.luma99 = percentile(luminance, count, 0.99);
        result.modulation = (percentile(luminance, count, 0.90)+1.0)/(percentile(luminance, count, 0.10)+1.0);
        const auto bounds = std::minmax_element(result.peak_bgr.begin(), result.peak_bgr.end());
        result.white_balance = *bounds.second ? *bounds.first / *bounds.second : 0;
        const auto total = std::accumulate(sum.begin(), sum.end(), Count{0});
        if (channel >= 0 && total) result.purity = static_cast<double>(sum[channel])/total;
        if (generic) {
            result.local_contrast = edge_count ? percentile(edges, edge_count, 0.95) : 0;
            const Count top_count = (count+4)/5;
            Count remaining = top_count;
            for (int value = 255; value >= 0 && remaining; --value) {
                if (!luminance[value]) continue;
                const Count take = (std::min)(remaining, luminance[value]);
                result.bright_saturation += saturation[value]*take/luminance[value]/top_count;
                remaining -= take;
            }
        }
        return result;
    }
};

TuneRegion center(TuneRegion area) {
    const int dx = area.width/20, dy = area.height/20;
    return {area.x+dx, area.y+dy, area.width-2*dx, area.height-2*dy};
}

const std::uint8_t* row_at(TunePixels pixels, TuneRegion area, int y) {
    return pixels.data + (area.y+y)*pixels.stride + area.x*3ULL;
}

std::array<Accumulator, kTuneBands> accumulate_colors(TunePixels pixels, const TuneColorMask& mask) {
    std::array<Accumulator, kTuneBands> all{};
    const auto area = mask.region;
    for (int y = 0; y < area.height; ++y) {
        const auto* row = row_at(pixels, area, y);
        for (int x = 0; x < area.width; ++x) {
            const auto color = mask.labels[static_cast<std::size_t>(y)*area.width+x];
            if (color < kTuneBands) all[color].add(row+x*3ULL);
        }
    }
    return all;
}

std::uint8_t classify_pixel(const std::uint8_t* pixel, int black_limit, int reference) {
    const auto high = std::max_element(pixel, pixel+3);
    const int min = *std::min_element(pixel, pixel+3);
    const int max = *high;
    if (max <= black_limit) return 4;
    if (max*5 >= 2*reference && min*2 >= max) return 0;
    const auto channel = static_cast<int>(high-pixel);
    const auto second = (std::max)(pixel[(channel+1)%3], pixel[(channel+2)%3]);
    if ((max-second)*25 <= max) return UINT8_MAX;
    return static_cast<std::uint8_t>(3-channel);
}

const std::uint8_t* at(TunePixels p, int x, int y) {
    return p.data + static_cast<std::size_t>(y)*p.stride + 3ULL*x;
}

int led_luma(const std::uint8_t* p) { return (19*p[0] + 183*p[1] + 54*p[2] + 128) >> 8; }

// The calibrated 5-by-3 card is recognized by independent interior patches. A tight
// full-screen selection is required; the margins and tilted corners are never scored.
std::shared_ptr<const LedScreenLayout> detect_led_screen(TunePixels pixels, TuneRegion roi) {
    if (roi.width < 250 || roi.height < 140) return {};
    const auto x = [&](int n) { return roi.x + n*roi.width/1000; };
    const auto y = [&](int n) { return roi.y + n*roi.height/1000; };
    const auto box = [&](int left, int top, int right, int bottom) {
        return TuneRegion{x(left), y(top), x(right)-x(left), y(bottom)-y(top)};
    };
    auto layout = std::make_shared<LedScreenLayout>();
    layout->region = roi;
    layout->white = box(426, 218, 567, 501);
    layout->green = box(411, 66, 552, 137);
    layout->black = box(636, 204, 741, 466);
    const auto means = [&](TuneRegion area) {
        std::array<double, 3> m{};
        unsigned count = 0;
        for (int py = area.y; py < area.y+area.height; py += 2) for (int px = area.x; px < area.x+area.width; px += 2) {
            const auto* p = at(pixels, px, py);
            for (int c = 0; c < 3; ++c) m[c] += p[c];
            ++count;
        }
        for (auto& value : m) value /= count;
        return m;
    };
    const auto white = means(layout->white), green = means(layout->green), black = means(layout->black);
    const auto red = means(box(257, 254, 350, 402)), blue = means(box(813, 230, 904, 373));
    if (*std::min_element(white.begin(), white.end()) < 105 || white[1] < black[1]+55 ||
        green[1] < green[2]+14 || green[1]+8 < green[0] ||
        red[2] < (std::max)(red[0], red[1])+18 || blue[0] < (std::max)(blue[1], blue[2])+18) return {};
    const auto w = layout->white;
    const int radius = (std::max)(2, roi.width/250);
    const int spacing = radius+2;
    for (int py = w.y+spacing; py < w.y+w.height-spacing; py += spacing) {
        for (int px = w.x+spacing; px < w.x+w.width-spacing; px += spacing) {
            int hx = px, hy = py, lx = px, ly = py;
            for (int dy = -radius; dy <= radius; ++dy) for (int dx = -radius; dx <= radius; ++dx) {
                const int value = led_luma(at(pixels, px+dx, py+dy));
                if (value > led_luma(at(pixels, hx, hy))) { hx = px+dx; hy = py+dy; }
                if (value < led_luma(at(pixels, lx, ly))) { lx = px+dx; ly = py+dy; }
            }
            if (led_luma(at(pixels, hx, hy))-led_luma(at(pixels, lx, ly)) >= 12)
                layout->dots.push_back({hx, hy, lx, ly});
        }
    }
    if (layout->dots.size() < 24) return {};
    for (int i = 215; i <= 467; i += 5) {
        const int px = x(586+(i-163)*70/1000), py = y(i);
        layout->edges.push_back({px, py, (std::max)(2,13*roi.width/1000), (std::max)(4,25*roi.width/1000)});
    }
    return layout;
}

using LedField = double LedReading::*;
constexpr std::array<LedField, 10> led_fields{{&LedReading::clipping, &LedReading::dot, &LedReading::white,
    &LedReading::green, &LedReading::green_signal, &LedReading::green_share, &LedReading::color,
    &LedReading::edge, &LedReading::black, &LedReading::separation}};

LedReading measure_led(TunePixels pixels, const LedScreenLayout& layout) {
    struct Patch {
        Histogram y{}, advantage{};
        std::array<double, 3> chroma{};
        Count count = 0, clipped = 0, green = 0, chroma_count = 0;
    };
    const auto patch = [&](TuneRegion area) {
        Patch result;
        for (int y = area.y; y < area.y+area.height; ++y) for (int x = area.x; x < area.x+area.width; ++x) {
            const auto* p = at(pixels, x, y);
            const int diff = p[1]-(std::max)(p[0], p[2]);
            ++result.count;
            ++result.y[led_luma(p)];
            ++result.advantage[(std::clamp)(diff,-128,127)+128];
            result.clipped += (std::max)({p[0],p[1],p[2]}) >= 250;
            result.green += diff >= 8;
            const int total = p[0]+p[1]+p[2];
            if (total > 96 && (std::min)({p[0],p[1],p[2]}) < 250) {
                for (int c = 0; c < 3; ++c) result.chroma[c] += static_cast<double>(p[c])/total;
                ++result.chroma_count;
            }
        }
        return result;
    };
    const auto w = patch(layout.white), g = patch(layout.green), b = patch(layout.black);
    const auto difference = [&](const auto& pairs, double fraction) {
        Histogram h{};
        for (auto p : pairs) ++h[(std::max)(0, led_luma(at(pixels,p[0],p[1]))-led_luma(at(pixels,p[2],p[3])))];
        return percentile(h,pairs.size(),fraction);
    };
    Histogram edges{};
    for (auto edge : layout.edges) {
        Histogram left{}, right{};
        for (int dx = edge[2]; dx <= edge[3]; ++dx) {
            ++left[led_luma(at(pixels,edge[0]-dx,edge[1]))];
            ++right[led_luma(at(pixels,edge[0]+dx,edge[1]))];
        }
        const Count n = edge[3]-edge[2]+1;
        ++edges[(std::max)(0, percentile(left,n,.5)-percentile(right,n,.5))];
    }
    double chroma = 0;
    if (w.chroma_count && g.chroma_count) for (int c = 0; c < 3; ++c) {
        const auto delta = w.chroma[c]/w.chroma_count-g.chroma[c]/g.chroma_count;
        chroma += delta*delta;
    }
    return {100.*w.clipped/w.count, static_cast<double>(difference(layout.dots,.5)),
        static_cast<double>(percentile(w.y,w.count,.9)), percentile(g.advantage,g.count,.5)-128.,
        static_cast<double>(percentile(g.y,g.count,.9)), 100.*g.green/g.count, std::sqrt(chroma),
        static_cast<double>(percentile(edges,layout.edges.size(),.5)), static_cast<double>(percentile(b.y,b.count,.9)),
        static_cast<double>(percentile(w.y,w.count,.5)-percentile(b.y,b.count,.5))};
}

void add_average(TuneMetrics& to, const TuneMetrics& from, double weight) {
    if (!from.present) return;
    to.present = true;
    for (int c = 0; c < 3; ++c) {
        to.mean_bgr[c] += weight*from.mean_bgr[c];
        to.peak_bgr[c] += weight*from.peak_bgr[c];
        to.clipped_bgr[c] += weight*from.clipped_bgr[c];
    }
    to.peak += weight*from.peak;
    to.peak999 += weight*from.peak999;
    to.clipped += weight*from.clipped;
    to.clipped_white += weight*from.clipped_white;
    to.mean_luma += weight*from.mean_luma;
    to.luma01 += weight*from.luma01;
    to.luma99 += weight*from.luma99;
    to.modulation += weight*(from.modulation-1);
    to.local_contrast += weight*from.local_contrast;
    to.bright_saturation += weight*from.bright_saturation;
    to.purity += weight*from.purity;
    to.white_balance += weight*from.white_balance;
}

double dark_penalty(double peak) { return 55*(std::max)(0.0, 1-peak/60); }
double clip_penalty(double clipped) { return clipped*(0.6+0.4*clipped); }
}

TuneClassification classify_tune_target(TunePixels pixels, TuneRegion region) {
    TuneClassification classification;
    if (!valid(pixels, region)) return classification;
    classification.led = detect_led_screen(pixels, region);
    if (classification.led) { classification.mode = TuneMode::LedScreen; return classification; }
    const auto roi = center(region);
    const auto count = static_cast<std::size_t>(roi.width)*roi.height;
    using Color = std::array<std::uint8_t, 3>;
    std::vector<Color> smoothed(count);
    Histogram brightness{};
    // A separable box mean reduces the effect of individual white LED cores and dark gaps.
    std::vector<std::array<int, 3>> vertical(static_cast<std::size_t>(roi.width));
    const auto update_row = [&](int y, int sign) {
        const auto* row = row_at(pixels, roi, std::clamp(y, 0, roi.height-1));
        for (int x = 0; x < roi.width; ++x) {
            for (int c = 0; c < 3; ++c) vertical[x][c] += sign*row[x*3ULL+c];
        }
    };
    for (int y = -2; y <= 2; ++y) update_row(y, 1);
    for (int y = 0; y < roi.height; ++y) {
        std::array<int, 3> total{};
        for (int x = -2; x <= 2; ++x) {
            for (int c = 0; c < 3; ++c) total[c] += vertical[std::clamp(x, 0, roi.width-1)][c];
        }
        for (int x = 0; x < roi.width; ++x) {
            auto& mean = smoothed[static_cast<std::size_t>(y)*roi.width+x];
            for (int c = 0; c < 3; ++c) {
                mean[c] = static_cast<std::uint8_t>((total[c]+12)/25);
                total[c] += vertical[(std::min)(x+3, roi.width-1)][c] - vertical[(std::max)(x-2, 0)][c];
            }
            ++brightness[(std::max)({mean[0], mean[1], mean[2]})];
        }
        update_row(y-2, -1);
        update_row(y+3, 1);
    }
    const int reference = percentile(brightness, count, 0.90);
    if (!reference) return classification;
    const int low = percentile(brightness, count, 0.10);
    const int mid = percentile(brightness, count, 0.37);
    const int black_limit = (std::min)(percentile(brightness, count, 0.28), (low+mid)/2);
    std::vector<std::uint8_t> labels(count);
    for (std::size_t i = 0; i < count; ++i) labels[i] = classify_pixel(smoothed[i].data(), black_limit, reference);
    auto mask = std::make_shared<TuneColorMask>();
    mask->region = roi;
    mask->labels.resize(count, UINT8_MAX);
    // Erode a one-pixel border where different colors meet.
    for (int y = 1; y+1 < roi.height; ++y) {
        for (int x = 1; x+1 < roi.width; ++x) {
            const auto i = static_cast<std::size_t>(y)*roi.width+x;
            const auto color = labels[i];
            if (color == labels[i-1] && color == labels[i+1] && color == labels[i-roi.width] && color == labels[i+roi.width]) {
                mask->labels[i] = color;
            }
        }
    }
    std::array<Accumulator, kTuneBands> stats{};
    for (std::size_t i = 0; i < count; ++i) {
        const auto color = mask->labels[i];
        if (color < kTuneBands) stats[color].add(smoothed[i].data());
    }
    const auto black = stats[4].finish(-1, false);
    const auto black_level = (std::max)({black.mean_bgr[0], black.mean_bgr[1], black.mean_bgr[2]});
    for (std::size_t i = 0; i < kTuneBands; ++i) {
        const int channel = main_channel[i];
        classification.features[i] = stats[i].finish(channel, false);
        classification.coverage[i] = static_cast<double>(stats[i].count)/count;
        const auto& means = classification.features[i].mean_bgr;
        const auto bounds = std::minmax_element(means.begin(), means.end());
        if (classification.coverage[i] < 0.03) continue;
        if (i == 0) classification.matched[i] = *bounds.first*2 >= *bounds.second && *bounds.second > 1.14*black_level;
        else if (i == 4) classification.matched[i] = black_level*1.25 < reference;
        else classification.matched[i] = means[channel] > (std::max)(means[(channel+1)%3], means[(channel+2)%3]) && means[channel] > 1.14*black_level;
    }
    if (std::all_of(classification.matched.begin(), classification.matched.end(), [](bool matched) { return matched; })) {
        classification.mode = TuneMode::TestCard;
        classification.mask = std::move(mask);
    }
    return classification;
}

TuneReading measure_tune_target(TunePixels pixels, TuneRegion region, const TuneClassification& classification) {
    TuneReading result;
    if (!valid(pixels, region)) return result;
    if (classification.led && valid(pixels, classification.led->region)) {
        result.led = measure_led(pixels, *classification.led);
    } else if (classification.mode == TuneMode::Generic) {
        const auto roi = center(region);
        Accumulator stats;
        for (int y = 0; y < roi.height; ++y) {
            const auto* row = row_at(pixels, roi, y);
            for (int x = 0; x < roi.width; ++x) {
                const auto* p = row+x*3ULL;
                stats.add_generic(p, x ? p-3 : nullptr, y ? p-pixels.stride : nullptr);
            }
        }
        result.overall = stats.finish(-1, true);
    } else if (classification.mask && valid(pixels, classification.mask->region)) {
        const auto stats = accumulate_colors(pixels, *classification.mask);
        for (std::size_t i = 0; i < kTuneBands; ++i) result.bands[i] = stats[i].finish(main_channel[i], false);
    }
    return result;
}

namespace {
double led_quantile(const std::array<TuneReading, kLedSamples>& samples, LedField field, double fraction) {
    std::array<double, kLedSamples> values{};
    std::transform(samples.begin(), samples.end(), values.begin(), [&](const auto& sample) { return sample.led.*field; });
    std::sort(values.begin(), values.end());
    const double index = fraction*(values.size()-1);
    return values[static_cast<std::size_t>(index)]*(1-index+std::floor(index)) +
        values[static_cast<std::size_t>(std::ceil(index))]*(index-std::floor(index));
}
}

TuneReading summarize_led_samples(const std::array<TuneReading, kLedSamples>& samples) {
    TuneReading result;
    for (auto field : led_fields) result.led.*field = led_quantile(samples, field, .5);
    return result;
}

bool accept_led_candidate(const std::array<TuneReading, kLedSamples>& samples,
                          const std::array<TuneReading, kLedSamples>& baseline) {
    const auto ref = summarize_led_samples(baseline).led;
    const auto reading = summarize_led_samples(samples).led;
    const auto low = [](const auto& group, LedField field) { return led_quantile(group, field, .1); };
    const auto spread = [&](const auto& group, LedField field) { return led_quantile(group, field, .9)-low(group,field); };
    return low(samples,&LedReading::white) >= .70*low(baseline,&LedReading::white) &&
        low(samples,&LedReading::green_signal) >= .60*low(baseline,&LedReading::green_signal) &&
        low(samples,&LedReading::edge) >= .75*low(baseline,&LedReading::edge) &&
        low(samples,&LedReading::separation) >= .75*low(baseline,&LedReading::separation) &&
        reading.clipping <= ref.clipping-(std::max)(3.,spread(baseline,&LedReading::clipping)) &&
        reading.dot >= ref.dot+(std::max)(3.,spread(baseline,&LedReading::dot)) &&
        reading.green_share >= (std::max)(5.,low(baseline,&LedReading::green_share)-5.) &&
        spread(samples,&LedReading::clipping) <= (std::max)(12.,3*spread(baseline,&LedReading::clipping)) &&
        spread(samples,&LedReading::green) <= (std::max)(12.,3*spread(baseline,&LedReading::green));
}

double score_tune_target(const TuneReading& reading, TuneMode mode) {
    if (mode == TuneMode::LedScreen) {
        const auto& m = reading.led;
        const auto unit = [](double value) { return (std::clamp)(value,0.,1.); };
        return (32*(.55*unit(1-m.clipping/100) + .45*unit(m.dot/150)) +
                22*(.55*unit(m.green/65) + .45*unit(m.green_share/80)) + 12*unit(m.color/.30) +
                16*unit(m.edge/180) + 8*(.60*unit(m.separation/200) + .40*unit(1-m.black/100)))/.90;
    }
    if (mode == TuneMode::Generic) {
        const auto& m = reading.overall;
        const double clipping = 0.7*clip_penalty(m.clipped_white) + 0.3*clip_penalty(m.clipped);
        return 52*(1-clipping) + 20*(std::min)(1.0, m.local_contrast/96) + 15*m.bright_saturation +
            13*(m.luma99-m.luma01)/255 - dark_penalty(m.peak);
    }
    double sum = 0;
    int count = 0;
    for (std::size_t i = 0; i < 4; ++i) {
        const auto& m = reading.bands[i];
        if (!m.present) continue;
        const int channel = main_channel[i];
        const double peak = channel < 0 ? m.peak : m.peak_bgr[channel];
        const double clipping = channel < 0 ? m.clipped_white : m.clipped_bgr[channel];
        sum += 52*(1-clip_penalty(clipping)) + 20*(std::min)(1.0, std::log2(m.modulation)/5) +
            23*(channel < 0 ? m.white_balance : m.purity) - dark_penalty(peak);
        ++count;
    }
    const auto& black = reading.bands.back();
    return (count ? sum/count : 0) + (black.present ? 5*(1-black.mean_luma/255) : 0);
}

bool summarize_tune_samples(const std::array<TuneReading, 5>& samples, TuneMode mode,
                            TuneReading& representative, double& score) {
    representative = {};
    if (mode == TuneMode::TestCard) {
        for (std::size_t k = 0; k < 3; ++k) {
            for (std::size_t i = 0; i < kTuneBands; ++i) add_average(representative.bands[i], samples[k].bands[i], 1.0/3);
        }
        score = score_tune_target(representative, mode);
        return false;
    }
    struct Sample { double score; std::size_t index; };
    std::array<Sample, 5> ranked{};
    for (std::size_t i = 0; i < ranked.size(); ++i) ranked[i] = {score_tune_target(samples[i], mode), i};
    std::stable_sort(ranked.begin(), ranked.end(), [](auto a, auto b) { return a.score < b.score; });
    const auto& center = samples[ranked[2].index].overall;
    std::array<Sample, 5> inliers{};
    std::size_t kept = 0;
    for (auto sample : ranked) {
        const auto& m = samples[sample.index].overall;
        if (std::abs(sample.score-ranked[2].score) <= 18 && std::abs(m.mean_luma-center.mean_luma) <= 32 &&
            std::abs(m.clipped_white-center.clipped_white) <= 0.25 && std::abs(m.bright_saturation-center.bright_saturation) <= 0.35) {
            inliers[kept++] = sample;
        }
    }
    const auto middle = inliers[kept/2];
    representative = samples[middle.index];
    score = (middle.score+inliers[(kept-1)/2].score)/2;
    return kept < ranked.size() || ranked.back().score-ranked.front().score > 14;
}

}
