#pragma once

#include "auto_tune_metrics.h"
#include <array>
#include <vector>

namespace tycapture {

enum class TuneProperty { Brightness, WhiteBalance, Contrast, Gamma, Exposure, Saturation, Backlight, Count };
inline constexpr auto kTuneProperties = static_cast<std::size_t>(TuneProperty::Count);
constexpr std::size_t tune_index(TuneProperty property) { return static_cast<std::size_t>(property); }
const char* tune_property_name(TuneProperty property);

struct TuneControl {
    bool available = false, manual_supported = false, automatic = false;
    long value = 0, minimum = 0, maximum = 0, step = 0;
};
using TuneSettings = std::array<TuneControl, kTuneProperties>;

struct TuneSample {
    TunePixels pixels{};
    std::uint64_t sequence = 0, received_tick = 0;
};

class TuneCamera {
public:
    virtual ~TuneCamera() = default;
    virtual TuneControl read(TuneProperty property) = 0;
    virtual bool write(TuneProperty property, long value, bool automatic) = 0;
    virtual std::uint64_t clock_ms() const = 0;
    virtual bool next_frame(std::uint64_t after, TuneSample& sample) = 0;
};

enum class TuneStage { Baseline, Manual, Brightness, Fine, WhiteBalance, Contrast, Gamma, Review, Finished };
enum class TuneStatus { Idle, Running, Complete, Cancelled, TimedOut, RestoreFailed };

struct TuneResult {
    TuneClassification classification{};
    TuneReading before{}, after{};
    TuneSettings original{}, final{};
    std::array<bool, kTuneProperties> skipped{}, changed{};
    double before_score = 0, after_score = 0;
    unsigned writes = 0;
    bool unstable = false, improved = false;
};

// Driven incrementally by the owner of the camera API. Each call consumes at most one fresh frame.
class AutoTuneSearch {
public:
    static constexpr unsigned max_writes = 60;
    static constexpr std::uint64_t search_ms = 20000;
    static constexpr std::uint64_t deadline_ms = 28000;

    void start(TuneCamera& camera, const TuneSample& initial, std::uint64_t now);
    void tick(TuneCamera& camera, std::uint64_t now);
    void cancel(TuneCamera& camera, TuneStatus status = TuneStatus::Cancelled);
    TuneStatus status() const { return status_; }
    TuneStage stage() const { return stage_; }
    const TuneResult& result() const { return result_; }
private:
    bool apply(TuneCamera& camera, const TuneSettings& target);
    void finish(TuneCamera& camera);
    bool next_candidate();
    bool next_led_candidate();
    void tick_led(TuneCamera& camera, std::uint64_t now);
    void prepare_stage();
    void schedule_pair(TuneProperty property, std::int64_t delta);
    bool writable(TuneProperty property) const;

    TuneResult result_{};
    TuneSettings current_{}, candidate_{}, anchor_{}, best_{};
    std::array<bool, kTuneProperties> touched_{}, unavailable_{};
    std::array<TuneReading, 5> samples_{};
    std::array<TuneReading, kLedSamples> led_samples_{}, led_baseline_{};
    TuneRegion region_{};
    TuneStatus status_ = TuneStatus::Idle;
    TuneStage stage_ = TuneStage::Baseline;
    TuneProperty property_ = TuneProperty::Brightness;
    std::vector<long> points_;
    std::size_t point_ = 0, count_ = 0;
    std::uint64_t started_ = 0, last_frame_ = 0, sequence_ = 0, written_at_ = 0;
    unsigned settle_ = 0;
    std::int64_t delta_ = 0;
    double local_score_ = 0;
    bool measuring_ = false;
    std::uint64_t led_next_sample_ = 0;
};

bool same_tune_control(TuneControl a, TuneControl b);
}
