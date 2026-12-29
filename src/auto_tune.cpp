#include "auto_tune.h"
#include <algorithm>
#include <limits>

namespace tycapture {
namespace {
constexpr double improvement = 0.12;
constexpr unsigned rollback_reserve = 2*static_cast<unsigned>(kTuneProperties)+4;
constexpr auto brightness = tune_index(TuneProperty::Brightness);
constexpr auto exposure = tune_index(TuneProperty::Exposure);

std::int64_t range_steps(const TuneControl& c) {
    return c.step > 0 ? (static_cast<std::int64_t>(c.maximum)-c.minimum)/c.step : 0;
}

bool valid_value(const TuneControl& c) {
    return c.step > 0 && c.value >= c.minimum && c.value <= c.maximum &&
        (static_cast<std::int64_t>(c.value)-c.minimum)%c.step == 0;
}

long value_at(const TuneControl& c, std::int64_t step) {
    return static_cast<long>(c.minimum + c.step*std::clamp<std::int64_t>(step, 0, range_steps(c)));
}
}

const char* tune_property_name(TuneProperty property) {
    constexpr std::array<const char*, kTuneProperties> names{{
        "brightness", "white_balance", "contrast", "gamma", "exposure", "saturation", "backlight"
    }};
    return names[tune_index(property)];
}

bool same_tune_control(TuneControl a, TuneControl b) {
    return a.available && b.available && a.automatic == b.automatic && (a.automatic || a.value == b.value);
}

void AutoTuneSearch::start(TuneCamera& camera, const TuneSample& initial, std::uint64_t now) {
    *this = AutoTuneSearch{};
    region_ = {0, 0, initial.pixels.width, initial.pixels.height};
    result_.classification = classify_tune_target(initial.pixels, region_);
    for (std::size_t i = 0; i < kTuneProperties; ++i) {
        auto control = camera.read(static_cast<TuneProperty>(i));
        result_.original[i] = control;
        const auto property = static_cast<TuneProperty>(i);
        const bool searches_value = property == TuneProperty::Brightness || property == TuneProperty::Contrast || property == TuneProperty::Gamma;
        result_.skipped[i] = !control.available ||
            (searches_value && (!control.manual_supported || control.automatic || !valid_value(control) || !range_steps(control)));
    }
    current_ = candidate_ = anchor_ = best_ = result_.original;
    started_ = last_frame_ = now;
    sequence_ = initial.sequence;
    const auto reading = measure_tune_target(initial.pixels, region_, result_.classification);
    if (result_.classification.mode == TuneMode::LedScreen) {
        led_samples_[count_++] = reading;
        led_next_sample_ = initial.received_tick+135;
    } else samples_[count_++] = reading;
    status_ = TuneStatus::Running;
    measuring_ = true;
}

bool AutoTuneSearch::apply(TuneCamera& camera, const TuneSettings& target) {
    bool success = true;
    for (std::size_t i = 0; i < kTuneProperties; ++i) {
        if (!target[i].available || same_tune_control(target[i], current_[i])) continue;
        const auto property = static_cast<TuneProperty>(i);
        ++result_.writes;
        touched_[i] = true;
        const bool wrote = camera.write(property, target[i].value, target[i].automatic);
        current_[i] = camera.read(property);
        if (!wrote || !same_tune_control(target[i], current_[i])) {
            success = false;
            unavailable_[i] = result_.skipped[i] = true;
        }
    }
    return success;
}

void AutoTuneSearch::cancel(TuneCamera& camera, TuneStatus status) {
    if (status_ != TuneStatus::Running) return;
    const bool restored = apply(camera, result_.original);
    result_.final = current_;
    status_ = restored ? status : TuneStatus::RestoreFailed;
    stage_ = TuneStage::Finished;
}

void AutoTuneSearch::finish(TuneCamera& camera) {
    if (!apply(camera, best_)) {
        cancel(camera, TuneStatus::RestoreFailed);
        return;
    }
    for (std::size_t i = 0; i < kTuneProperties; ++i) {
        if (touched_[i]) current_[i] = camera.read(static_cast<TuneProperty>(i));
        if (touched_[i] && !same_tune_control(best_[i], current_[i])) {
            cancel(camera, TuneStatus::RestoreFailed);
            return;
        }
        result_.changed[i] = touched_[i] && !same_tune_control(result_.original[i], current_[i]);
    }
    result_.final = current_;
    status_ = TuneStatus::Complete;
    stage_ = TuneStage::Finished;
}

bool AutoTuneSearch::writable(TuneProperty property) const {
    const auto i = tune_index(property);
    const auto& c = anchor_[i];
    return !unavailable_[i] && c.available && c.manual_supported && !c.automatic && valid_value(c) && range_steps(c) > 0;
}

void AutoTuneSearch::schedule_pair(TuneProperty property, std::int64_t delta) {
    property_ = property;
    points_.clear();
    point_ = 0;
    if (!writable(property)) return;
    const auto& c = anchor_[tune_index(property)];
    const auto center = (static_cast<std::int64_t>(c.value)-c.minimum)/c.step;
    for (auto direction : {-1, 1}) {
        const auto value = value_at(c, center + direction*delta);
        if (value != c.value) points_.push_back(value);
    }
}

void AutoTuneSearch::prepare_stage() {
    points_.clear();
    point_ = 0;
    const auto steps = range_steps(anchor_[brightness]);
    switch (stage_) {
    case TuneStage::Brightness: {
        property_ = TuneProperty::Brightness;
        if (!writable(property_)) break;
        const auto intervals = (std::min)(steps, std::int64_t{7});
        for (std::int64_t i = 0; i <= intervals; ++i) {
            const auto value = value_at(anchor_[brightness], (i*steps+intervals/2)/intervals);
            if (value != anchor_[brightness].value) points_.push_back(value);
        }
        break;
    }
    case TuneStage::Fine:
        delta_ = (std::max)(std::int64_t{1}, (steps+13)/14);
        schedule_pair(TuneProperty::Brightness, delta_);
        break;
    case TuneStage::WhiteBalance:
        if (result_.classification.mode == TuneMode::TestCard) {
            delta_ = (std::max)(std::int64_t{1}, range_steps(anchor_[tune_index(TuneProperty::WhiteBalance)])/12);
            schedule_pair(TuneProperty::WhiteBalance, delta_);
        }
        break;
    case TuneStage::Contrast:
    case TuneStage::Gamma: {
        const auto property = stage_ == TuneStage::Contrast ? TuneProperty::Contrast : TuneProperty::Gamma;
        delta_ = (std::max)(std::int64_t{1}, range_steps(anchor_[tune_index(property)])/12);
        schedule_pair(property, delta_);
        break;
    }
    case TuneStage::Review:
        delta_ = (std::max)(std::int64_t{1}, (steps+63)/64);
        schedule_pair(TuneProperty::Brightness, delta_);
        break;
    default: break;
    }
}

bool AutoTuneSearch::next_candidate() {
    if (stage_ == TuneStage::Baseline) {
        stage_ = TuneStage::Manual;
        candidate_ = anchor_;
        bool changed = false;
        for (auto property : {TuneProperty::Exposure, TuneProperty::WhiteBalance}) {
            if (property == TuneProperty::WhiteBalance && result_.classification.mode == TuneMode::Generic) continue;
            const auto i = tune_index(property);
            auto& c = candidate_[i];
            if (!c.available || !c.manual_supported || !valid_value(c)) { result_.skipped[i] = true; continue; }
            if (c.automatic) { c.automatic = false; changed = true; }
        }
        if (changed) return true;
    }
    for (;;) {
        while (point_ < points_.size() && writable(property_)) {
            const auto value = points_[point_++];
            const auto i = tune_index(property_);
            if (anchor_[i].value == value) continue;
            candidate_ = anchor_;
            candidate_[i].value = value;
            return true;
        }
        const bool refine = stage_ == TuneStage::Fine || stage_ == TuneStage::Review ||
            stage_ == TuneStage::WhiteBalance || stage_ == TuneStage::Contrast || stage_ == TuneStage::Gamma;
        if (refine && delta_ > 1 && writable(property_) && point_) {
            delta_ /= 2;
            schedule_pair(property_, delta_);
            continue;
        }
        if (stage_ == TuneStage::Review) return false;
        stage_ = static_cast<TuneStage>(static_cast<int>(stage_)+1);
        prepare_stage();
    }
}

bool AutoTuneSearch::next_led_candidate() {
    constexpr std::array<long, 4> exposures{{-10,-9,-8,-9}};
    const auto& e = result_.original[exposure];
    const auto& b = result_.original[brightness];
    if (unavailable_[exposure] || unavailable_[brightness] || !e.available || !e.manual_supported ||
        !b.available || !b.manual_supported || b.automatic || !valid_value(e) || !valid_value(b)) return false;
    while (point_ < exposures.size()) {
        candidate_ = result_.original;
        candidate_[exposure].value = exposures[point_];
        candidate_[exposure].automatic = false;
        if (point_+1 != exposures.size()) candidate_[brightness].value = 120;
        ++point_;
        if (valid_value(candidate_[brightness]) && valid_value(candidate_[exposure]) &&
            (!same_tune_control(candidate_[exposure],result_.original[exposure]) ||
             !same_tune_control(candidate_[brightness],result_.original[brightness]))) return true;
    }
    return false;
}

void AutoTuneSearch::tick_led(TuneCamera& camera, std::uint64_t now) {
    TuneSample frame;
    if (!camera.next_frame(sequence_,frame) || frame.sequence <= sequence_) return;
    sequence_ = frame.sequence;
    if (frame.pixels.width != region_.width || frame.pixels.height != region_.height) return;
    last_frame_ = now;
    if (frame.received_tick < led_next_sample_) return;
    led_next_sample_ = frame.received_tick+135+(37*count_)%91;
    led_samples_[count_++] = measure_tune_target(frame.pixels,region_,result_.classification);
    if (count_ < led_samples_.size()) return;
    count_ = 0;
    const auto reading = summarize_led_samples(led_samples_);
    const auto score = score_tune_target(reading,TuneMode::LedScreen);
    if (stage_ == TuneStage::Baseline) {
        led_baseline_ = led_samples_;
        result_.before = result_.after = reading;
        result_.before_score = result_.after_score = score;
        stage_ = TuneStage::Manual;
    } else if (stage_ == TuneStage::Review) {
        if (!accept_led_candidate(led_samples_,led_baseline_) || score <= result_.before_score+improvement) {
            result_.unstable = true;
            result_.improved = false;
            best_ = result_.original;
            result_.after = result_.before;
            result_.after_score = result_.before_score;
        } else {
            result_.after = reading;
            result_.after_score = score;
        }
        finish(camera);
        return;
    } else if (accept_led_candidate(led_samples_,led_baseline_) && score > result_.after_score+improvement) {
        best_ = current_;
        result_.after = reading;
        result_.after_score = score;
        result_.improved = true;
    }
    if (next_led_candidate()) {
        if (!apply(camera,candidate_)) { cancel(camera); return; }
    } else if (result_.improved) {
        stage_ = TuneStage::Review;
        if (!apply(camera,best_)) { cancel(camera); return; }
    } else { finish(camera); return; }
    led_next_sample_ = camera.clock_ms()+2200;
}

void AutoTuneSearch::tick(TuneCamera& camera, std::uint64_t now) {
    if (status_ != TuneStatus::Running) return;
    if (now-started_ >= deadline_ms || now-last_frame_ >= 5000) { cancel(camera, TuneStatus::TimedOut); return; }
    if (result_.classification.mode == TuneMode::LedScreen) { tick_led(camera,now); return; }
    if (stage_ != TuneStage::Baseline && now-started_ >= search_ms) { finish(camera); return; }
    if (measuring_) {
        TuneSample frame;
        if (!camera.next_frame(sequence_, frame) || frame.sequence <= sequence_) return;
        sequence_ = frame.sequence;
        if (frame.received_tick < written_at_ || frame.pixels.width != region_.width || frame.pixels.height != region_.height) return;
        last_frame_ = now;
        if (settle_) { --settle_; return; }
        samples_[count_++] = measure_tune_target(frame.pixels, region_, result_.classification);
        const auto mode = result_.classification.mode;
        if (count_ < (mode == TuneMode::Generic ? 5U : 3U)) return;
        TuneReading reading;
        double score = 0;
        result_.unstable |= summarize_tune_samples(samples_, mode, reading, score);
        if (stage_ == TuneStage::Baseline) {
            result_.before = result_.after = reading;
            result_.before_score = result_.after_score = local_score_ = score;
        } else {
            if (stage_ == TuneStage::Manual || score > local_score_+improvement) {
                local_score_ = score;
                anchor_ = current_;
            }
            if (score > result_.after_score+(result_.improved ? 0 : improvement)) {
                result_.improved = true;
                result_.after = reading;
                result_.after_score = score;
                best_ = current_;
            }
        }
        measuring_ = false;
        count_ = 0;
    }
    if (result_.writes >= max_writes-rollback_reserve || !next_candidate()) { finish(camera); return; }
    const auto prior = current_;
    if (!apply(camera, candidate_)) {
        if (stage_ != TuneStage::Manual) {
            if (!apply(camera, prior)) cancel(camera, TuneStatus::RestoreFailed);
            return;
        }
        // Keep manual mode changes that worked while restoring each one that failed.
        auto manual = current_;
        for (std::size_t i = 0; i < kTuneProperties; ++i) if (unavailable_[i]) manual[i] = prior[i];
        if (!apply(camera, manual)) { cancel(camera, TuneStatus::RestoreFailed); return; }
    }
    written_at_ = camera.clock_ms();
    settle_ = 2;
    measuring_ = true;
}
}
