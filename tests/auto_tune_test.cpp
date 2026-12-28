#include "auto_tune_session.h"
#include <algorithm>
#include <cassert>
#include <cstdlib>

using namespace tycapture;
namespace {
using Color = std::array<std::uint8_t, 3>;
struct Image {
    int width, height;
    std::size_t stride;
    std::vector<std::uint8_t> data;
    Image(int w, int h) : width(w), height(h), stride((w*3+3)&~3U), data(stride*h) {}
    TunePixels pixels() const { return {data.data(), data.size(), stride, width, height}; }
    TuneRegion region() const { return {0, 0, width, height}; }
    void put(int x, int y, Color color) { std::copy(color.begin(), color.end(), data.data()+y*stride+3ULL*x); }
};
constexpr std::array<Color, 5> normal{{{170, 175, 180}, {12, 25, 150}, {113, 145, 15}, {163, 19, 14}, {9, 10, 11}}};
constexpr std::array<Color, 5> dark{{{46, 52, 54}, {8, 10, 39}, {18, 25, 8}, {43, 8, 9}, {14, 15, 16}}};

Image blocks(const std::array<Color, 5>& colors, bool matrix = false, bool dots = false) {
    Image image(matrix ? 1920 : 253, matrix ? 1080 : 103);
    for (int y = 0; y < image.height; ++y) {
        for (int x = 0; x < image.width; ++x) {
            const auto i = matrix ? (x/32+2*(y/32))%5 : (x*5)/image.width;
            auto color = colors[i];
            if (matrix && (x%32 == 0 || y%32 == 0)) {
                for (int c = 0; c < 3; ++c) color[c] = static_cast<std::uint8_t>((color[c]+colors[(i+4)%5][c])/2);
            }
            if (dots && i != 4) {
                if (x%4 == 0 && y%4 == 0) color = {255, 255, 255};
                if (x%4 == 2 || y%4 == 2) color = {6, 6, 6};
            }
            image.put(x,y,color);
        }
    }
    return image;
}

void test_test_card() {
    auto image = blocks(normal);
    const auto cls = classify_tune_target(image.pixels(), image.region());
    assert(cls.mode == TuneMode::TestCard);
    const auto reading = measure_tune_target(image.pixels(), image.region(), cls);
    assert(reading.bands[2].peak_bgr[1] == 145);
    assert(reading.bands[2].mean_bgr[0]/reading.bands[2].mean_bgr[1] > 0.77);
    assert(reading.bands[1].purity > 0.75);
    assert(reading.bands.back().mean_luma == 10);
    assert(reading.bands[0].clipped_white == 0);
    for (int y = 0; y < image.height; ++y) for (int x = 0; x < image.width/5; ++x) image.put(x, y, {255, 255, 255});
    const auto clipped = measure_tune_target(image.pixels(), image.region(), cls);
    assert(clipped.bands[0].clipped_white > 0.99);
    assert(score_tune_target(clipped, cls.mode) < score_tune_target(reading, cls.mode));
    for (const auto& samples : {blocks(normal, true), blocks(dark, true), blocks(normal, true, true)}) {
        const auto crop = TuneRegion{7, 814, samples.width-14, samples.height-814};
        const auto detected = classify_tune_target(samples.pixels(), crop);
        assert(detected.mode == TuneMode::TestCard);
        for (double coverage : detected.coverage) assert(coverage >= .03);
    }
}

void test_generic() {
    Image red(80, 60), gradient(80, 60), over(80, 60);
    for (int y = 0; y < red.height; ++y) {
        for (int x = 0; x < red.width; ++x) {
            const auto v = static_cast<std::uint8_t>(30+(x+y)%90);
            red.put(x, y, {10, 12, static_cast<std::uint8_t>(x%3 ? 180 : 30)});
            gradient.put(x, y, {v, static_cast<std::uint8_t>(v+x/2), static_cast<std::uint8_t>(v+y/2)});
            over.put(x, y, x == 1 ? Color{40, 40, 40} : Color{252, 254, 255});
        }
    }
    double scores[3]{};
    for (std::size_t i = 0; i < 3; ++i) {
        const auto& image = *std::array<const Image*, 3>{{&red, &gradient, &over}}[i];
        const auto cls = classify_tune_target(image.pixels(), image.region());
        assert(cls.mode == TuneMode::Generic);
        const auto m = measure_tune_target(image.pixels(), image.region(), cls).overall;
        assert(m.present);
        if (i == 0) assert(m.local_contrast > 0 && m.bright_saturation > .9 && m.peak999 == 180);
        if (i == 1) assert(m.luma99 > m.luma01 && m.clipped == 0);
        if (i == 2) assert(m.clipped == 1 && m.clipped_white == 1);
        scores[i] = score_tune_target({m, {}}, cls.mode);
    }
    assert(scores[0] > scores[2] && scores[1] > scores[2]);
    const auto red_m = measure_tune_target(red.pixels(), red.region(), {});
    const auto over_m = measure_tune_target(over.pixels(), over.region(), {});
    const std::array<TuneReading, 5> group{over_m, red_m, red_m, red_m, over_m};
    TuneReading representative;
    double score = 0;
    assert(summarize_tune_samples(group, TuneMode::Generic, representative, score));
    assert(representative.overall.clipped_white == 0 && score == scores[0]);
}

struct SimulatedCamera : TuneCamera {
    static constexpr auto brightness = tune_index(TuneProperty::Brightness);
    static constexpr auto exposure = tune_index(TuneProperty::Exposure);
    static constexpr auto white_balance = tune_index(TuneProperty::WhiteBalance);
    TuneSettings settings{};
    Image frame{60, 50};
    std::uint64_t now = 1, sequence = 0;
    bool flat = false, paused = false, test_card = false;
    unsigned writes = 0, rejected = 0;
    bool reject_gamma = true;
    SimulatedCamera() {
        settings[brightness] = {true, true, false, 0, 0, 31, 1};
        settings[exposure] = {true, true, true, -14, -14, -5, 1};
        settings[white_balance] = {true, true, true, 150, 0, 511, 1};
        settings[tune_index(TuneProperty::Gamma)] = {true, true, false, 3, 1, 7, 1};
    }
    TuneControl read(TuneProperty property) override { return settings[tune_index(property)]; }
    bool write(TuneProperty property, long value, bool automatic) override {
        ++writes;
        if (reject_gamma && property == TuneProperty::Gamma) { ++rejected; return false; }
        auto& control = settings[tune_index(property)];
        assert(control.available && value >= control.minimum && value <= control.maximum);
        control.value = value;
        control.automatic = automatic;
        return true;
    }
    std::uint64_t clock_ms() const override { return now; }
    bool next_frame(std::uint64_t after, TuneSample& sample) override {
        if (paused) return false;
        assert(sequence >= after);
        const int strength = flat ? 100 : 170-4*std::abs(static_cast<int>(settings[brightness].value)-17);
        if (test_card) {
            auto colors = normal;
            if (!flat && settings[exposure].automatic) colors[0] = {255, 255, 255};
            frame = blocks(colors);
        } else {
            for (int y = 0; y < frame.height; ++y) for (int x = 0; x < frame.width; ++x) {
                const auto v = static_cast<std::uint8_t>(x%2 ? strength : 24);
                frame.put(x,y,{8, 10, v});
            }
        }
        sample = {frame.pixels(), ++sequence, now};
        return true;
    }
};

void test_search(bool flat, bool cancel, bool test_card = false, bool timeout = false) {
    SimulatedCamera camera;
    camera.flat = flat;
    camera.test_card = test_card;
    AutoTuneSearch search;
    TuneSample first;
    assert(camera.next_frame(0, first));
    search.start(camera, first, camera.now);
    const auto original = camera.settings;
    for (int i = 0; i < 700 && search.status() == TuneStatus::Running; ++i) {
        camera.now += 40;
        search.tick(camera, camera.now);
        if (cancel && camera.writes) search.cancel(camera);
        if (timeout) camera.paused = true;
    }
    const auto& result = search.result();
    assert(camera.writes <= AutoTuneSearch::max_writes);
    assert(result.classification.mode == (test_card ? TuneMode::TestCard : TuneMode::Generic));
    assert(same_tune_control(camera.settings[camera.white_balance], original[camera.white_balance]) || test_card);
    if (cancel || flat || timeout) {
        assert(search.status() == (cancel ? TuneStatus::Cancelled : timeout ? TuneStatus::TimedOut : TuneStatus::Complete));
        for (std::size_t i = 0; i < kTuneProperties; ++i) if (original[i].available) assert(same_tune_control(camera.settings[i], original[i]));
        assert(!result.improved);
    } else {
        assert(search.status() == TuneStatus::Complete && result.improved);
        assert(camera.rejected == 1 && result.skipped[tune_index(TuneProperty::Gamma)]);
        assert(result.skipped[tune_index(TuneProperty::Contrast)]);
        if (test_card) assert(!camera.settings[camera.exposure].automatic);
        else assert(camera.settings[camera.brightness].value == 17);
    }
}

void test_undo(bool partial_failure) {
    SimulatedCamera camera;
    camera.test_card = true;
    const auto before = camera.settings;
    AutoTuneSearch search;
    TuneSample first;
    assert(camera.next_frame(0, first));
    search.start(camera, first, camera.now);
    for (int i = 0; i < 700 && search.status() == TuneStatus::Running; ++i) {
        camera.now += 40;
        search.tick(camera, camera.now);
    }
    assert(search.status() == TuneStatus::Complete && search.result().improved);
    assert(!camera.settings[camera.exposure].automatic);
    constexpr auto gamma = tune_index(TuneProperty::Gamma);
    camera.settings[gamma].value = 6;
    camera.settings[camera.white_balance].value = 200;
    camera.settings[camera.white_balance].automatic = false;
    camera.reject_gamma = partial_failure;

    AutoTuneUndoState checkpoint;
    assert(!checkpoint.matches(12, 28));
    FocusTargetSnapshot target;
    target.active = true;
    target.session = 12;
    target.split = true;
    target.slot = 1;
    checkpoint = {target, 28, search.result().original, search.result().changed};
    if (partial_failure) checkpoint.saved[gamma] = true;
    assert(checkpoint.matches(12, 28));
    assert(!checkpoint.matches(13, 28));
    assert(!checkpoint.matches(12, 29));
    assert(checkpoint.target.slot == 1);

    AutoTuneUndoSummary summary;
    std::array<bool, kTuneProperties> remembered{};
    const auto persist = [&](const TuneSettings& originals, const auto& save) {
        for (std::size_t i = 0; i < kTuneProperties; ++i) if (save[i]) {
            assert(originals[i].value == before[i].value && originals[i].automatic == before[i].automatic);
            remembered[i] = true;
        }
        return S_OK;
    };
    const HRESULT hr = checkpoint.restore(camera, persist, &summary);
    assert(hr == (partial_failure ? kAutoTuneRestoreError : S_OK));
    assert(summary.restored == (partial_failure ? 3U : 4U));
    assert(summary.failed == (partial_failure ? 1U : 0U));
    assert(remembered[camera.exposure] && remembered[camera.white_balance]);
    assert(checkpoint.matches(12, 28) == partial_failure);
    for (std::size_t i = 0; i < kTuneProperties; ++i) if (before[i].available) {
        assert(camera.settings[i].value == (partial_failure && i == gamma ? 6 : before[i].value));
        assert(camera.settings[i].automatic == before[i].automatic);
    }
    if (partial_failure) {
        assert(!remembered[gamma]);
        camera.reject_gamma = false;
        summary = {};
        assert(SUCCEEDED(checkpoint.restore(camera, persist, &summary)));
        assert(remembered[gamma] && !checkpoint.matches(12, 28));
        assert(camera.settings[gamma].value == before[gamma].value);
    }
}
}

int main() {
    test_test_card();
    test_generic();
    test_search(false, false);
    test_search(true, false);
    test_search(false, true);
    test_search(false, false, false, true);
    test_search(false, false, true);
    test_undo(false);
    test_undo(true);
}
