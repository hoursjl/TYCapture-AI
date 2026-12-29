#include "auto_tune_session.h"
#include "agent_protocol.h"
#include "camera_control_settings.h"
#include "frame_crop.h"
#include "ui_localization.h"
#include <algorithm>
#include <cmath>
#include <functional>
#include <iomanip>
#include <locale>
#include <new>
#include <sstream>

namespace tycapture {
namespace {
constexpr HRESULT mismatch = HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);
constexpr HRESULT busy_error = HRESULT_FROM_WIN32(ERROR_BUSY);
constexpr HRESULT not_found = HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
constexpr std::array<long, kTuneProperties> property_ids{{
    VideoProcAmp_Brightness, VideoProcAmp_WhiteBalance, VideoProcAmp_Contrast, VideoProcAmp_Gamma,
    CameraControl_Exposure, VideoProcAmp_Saturation, VideoProcAmp_BacklightCompensation
}};
constexpr std::array<const char*, kTuneBands> colors{{"white", "red", "green", "blue", "black"}};
constexpr std::array<const wchar_t*, kTuneBands> color_labels{{L"White", L"Red", L"Green", L"Blue", L"Black"}};
constexpr std::array<const wchar_t*, kTuneProperties> control_labels{{
    L"Brightness", L"White balance", L"Contrast", L"Gamma", L"Exposure", L"Saturation", L"Backlight compensation"
}};

TuneSample sample_of(const VideoFrame& frame) {
    return {{frame.pixels.data(), frame.pixels.size(), static_cast<std::size_t>(frame.stride),
             static_cast<int>(frame.width), static_cast<int>(frame.height)}, frame.sequence, frame.received_tick};
}

ControlKind control_kind(std::size_t index) {
    return index == tune_index(TuneProperty::Exposure) ? ControlKind::Camera : ControlKind::VideoProcAmp;
}

SavedCameraControl saved_control(std::size_t index, const TuneControl& control) {
    return {control_kind(index), property_ids[index], control.value,
            control.automatic ? VideoProcAmp_Flags_Auto : VideoProcAmp_Flags_Manual, true};
}

struct TuneSaveProtection {
    const TuneSettings& original;
    std::array<bool, kTuneProperties>& added;
};

class DriverCamera final : public TuneCamera {
public:
    using Capture = std::function<HRESULT(std::uint64_t, VideoFrame&)>;
    explicit DriverCamera(Preview* preview, Capture capture = {}, TuneSaveProtection* protection = nullptr)
        : preview_(preview), capture_(std::move(capture)), protection_(protection) {}
    TuneControl read(TuneProperty property) override {
        if (!preview_) return {};
        VideoControl control{};
        const long id = property_ids[tune_index(property)];
        const HRESULT hr = property == TuneProperty::Exposure ? preview_->get_camera_control(id, control)
            : preview_->get_video_control(id, control);
        if (FAILED(hr) || (control.flags != VideoProcAmp_Flags_Auto && control.flags != VideoProcAmp_Flags_Manual)) return {};
        return {true, (control.capabilities & VideoProcAmp_Flags_Manual) != 0, control.flags == VideoProcAmp_Flags_Auto,
                control.value, control.minimum, control.maximum, control.step};
    }
    bool write(TuneProperty property, long value, bool automatic) override {
        if (!preview_) return false;
        const auto index = tune_index(property);
        // Protect the original settings before the driver can change its live mode.
        if (protection_ && preview_->control_save_overrides().keep(saved_control(index, protection_->original[index]))) {
            protection_->added[index] = true;
        }
        const auto flags = automatic ? VideoProcAmp_Flags_Auto : VideoProcAmp_Flags_Manual;
        const auto id = property_ids[index];
        return SUCCEEDED(property == TuneProperty::Exposure ? preview_->set_camera_control(id, value, flags)
                                                            : preview_->set_video_control(id, value, flags));
    }
    std::uint64_t clock_ms() const override { return GetTickCount64(); }
    bool next_frame(std::uint64_t after, TuneSample& sample) override {
        if (!capture_ || FAILED(capture_(after, frame_))) return false;
        sample = sample_of(frame_);
        return sample.sequence > after;
    }
private:
    Preview* preview_;
    Capture capture_;
    TuneSaveProtection* protection_;
    VideoFrame frame_;
};

HRESULT persist(Preview& preview, const TuneSettings& settings, const std::array<bool, kTuneProperties>& changed) try {
    SavedCameraControls saved;
    for (std::size_t i = 0; i < kTuneProperties; ++i) {
        if (changed[i]) saved.push_back(saved_control(i, settings[i]));
    }
    return saved.empty() ? S_OK : preview.remember_camera_controls(saved);
} catch (const std::bad_alloc&) { return E_OUTOFMEMORY; }

AutoTuneUndoState undo_state(Preview* preview, FocusTargetSnapshot target, std::uint64_t session, const TuneSettings& original) {
    AutoTuneUndoState state{std::move(target), session, original, {}};
    if (!preview || preview->session_id() != session) return state;
    for (std::size_t i = 0; i < kTuneProperties; ++i) {
        const auto* baseline = preview->control_save_overrides().find(control_kind(i), property_ids[i]);
        if (!baseline) continue;
        // Repeat adjustments must still undo to the original settings for this camera.
        auto& control = state.original[i];
        control.available = true;
        control.value = baseline->value;
        control.automatic = baseline->flags == VideoProcAmp_Flags_Auto;
        state.saved[i] = true;
    }
    return state;
}

TuneRegion area(TunePixels pixels) { return {0, 0, pixels.width, pixels.height}; }
const char* mode_name(TuneMode mode) {
    if (mode == TuneMode::LedScreen) return "led_screen";
    return mode == TuneMode::TestCard ? "testcard" : "generic";
}
const wchar_t* mode_label(TuneMode mode) {
    if (mode == TuneMode::LedScreen) return localize_ui_text(L"Full-screen LED mode");
    return localize_ui_text(mode == TuneMode::TestCard ? L"Test card mode" : L"Generic mode");
}

bool blue_cast(const TuneResult& result) {
    const auto& green = result.after.bands[2];
    return green.present && green.mean_bgr[1] > 0 && green.mean_bgr[0]/green.mean_bgr[1] >= 0.65;
}

bool clipping_at_exposure_min(const TuneResult& result) {
    const auto& exposure = result.final[tune_index(TuneProperty::Exposure)];
    const auto& reading = result.after;
    const auto clipping = result.classification.mode == TuneMode::Generic ? reading.overall.clipped :
        (std::max)({reading.bands[0].clipped, reading.bands[1].clipped, reading.bands[2].clipped, reading.bands[3].clipped});
    return exposure.available && !exposure.automatic && exposure.value == exposure.minimum && clipping > 0;
}

void metrics_fields(std::ostream& out, const TuneMetrics& m) {
    const auto triple = [&](const auto& values) { out << '[' << values[0] << ',' << values[1] << ',' << values[2] << ']'; };
    out << "{\"mean_bgr\":"; triple(m.mean_bgr);
    out << ",\"peak_bgr\":"; triple(m.peak_bgr);
    out << ",\"clipped_bgr\":"; triple(m.clipped_bgr);
    out << ",\"peak\":" << m.peak << ",\"peak999\":" << m.peak999 << ",\"clipped\":" << m.clipped
        << ",\"clipped_white\":" << m.clipped_white << ",\"mean_luma\":" << m.mean_luma << ",\"luma01\":" << m.luma01
        << ",\"luma99\":" << m.luma99 << ",\"dynamic_range\":" << m.luma99-m.luma01
        << ",\"modulation\":" << m.modulation << ",\"local_contrast\":" << m.local_contrast
        << ",\"bright_saturation\":" << m.bright_saturation << ",\"purity\":" << m.purity
        << ",\"white_balance\":" << m.white_balance << '}';
}

void metrics_json(std::ostream& out, const TuneClassification& classification, const TuneReading& reading) {
    out << "{\"mode\":\"" << mode_name(classification.mode) << "\",\"classification\":{";
    for (std::size_t i = 0; i < kTuneBands; ++i) {
        if (i) out << ',';
        const auto& f = classification.features[i];
        out << '"' << colors[i] << "\":";
        if (!f.present) { out << "null"; continue; }
        out << "{\"matched\":" << classification.matched[i] << ",\"coverage\":" << classification.coverage[i] << ",\"mean_bgr\":[" << f.mean_bgr[0] << ','
            << f.mean_bgr[1] << ',' << f.mean_bgr[2] << "]}";
    }
    out << '}';
    if (classification.mode == TuneMode::LedScreen) {
        const auto& m = reading.led;
        out << ",\"led\":{\"white_clip_percent\":" << m.clipping << ",\"dot_contrast\":" << m.dot
            << ",\"green_advantage\":" << m.green << ",\"white_green_chroma\":" << m.color
            << ",\"edge_contrast\":" << m.edge << ",\"black_p90\":" << m.black << '}';
    } else if (classification.mode == TuneMode::Generic) {
        out << ",\"overall\":";
        metrics_fields(out, reading.overall);
    } else {
        out << ",\"bands\":{";
        for (std::size_t i = 0; i < kTuneBands; ++i) {
            if (i) out << ',';
            out << '"' << colors[i] << "\":";
            if (reading.bands[i].present) metrics_fields(out, reading.bands[i]);
            else out << "null";
        }
        out << '}';
    }
    out << '}';
}

void settings_json(std::ostream& out, const TuneSettings& settings) {
    out << '{';
    for (std::size_t i = 0; i < settings.size(); ++i) {
        if (i) out << ',';
        const auto& p = settings[i];
        out << '"' << tune_property_name(static_cast<TuneProperty>(i)) << "\":";
        if (p.available) out << "{\"value\":" << p.value << ",\"automatic\":" << p.automatic << '}';
        else out << "null";
    }
    out << '}';
}

HRESULT preview_status(const Preview& preview) {
    if (!preview.running()) return VFW_E_NOT_CONNECTED;
    if (preview.preview_paused()) return VFW_E_WRONG_STATE;
    return S_OK;
}
}

std::uint64_t AutoTuneSession::session_id() const { return split_.running() ? split_.session_id() : preview_.session_id(); }

Preview* AutoTuneSession::camera(const FocusTargetSnapshot& target) const {
    if (target.split) {
        if (!split_.running() || split_.session_id() != target.session || target.slot < 0) return nullptr;
        auto* source = split_.source_preview(static_cast<unsigned int>(target.slot));
        return source && source->device_id() == target.source_id ? source : nullptr;
    }
    return !split_.running() && preview_.running() && preview_.session_id() == target.session &&
        preview_.device_id() == target.source_id ? &preview_ : nullptr;
}

HRESULT AutoTuneSession::ready(std::uint64_t expected_session) const {
    if (!session_id()) return VFW_E_NOT_CONNECTED;
    if (expected_session != session_id()) return mismatch;
    if (!split_.running() && FAILED(preview_status(preview_))) return VFW_E_WRONG_STATE;
    const auto& target = focus_.snapshot();
    if (!target.active) return not_found;
    const HRESULT hr = focus_.validate(split_.running(), expected_session,
        split_.running() ? split_.geometry_revision() : preview_.geometry_revision(), target.target_revision);
    if (FAILED(hr)) return hr;
    if (!camera(target)) return mismatch;
    return S_OK;
}

HRESULT AutoTuneSession::capture(const FocusTargetSnapshot& target, std::uint64_t after, VideoFrame& cropped) const {
    VideoFrame frame;
    const auto current_geometry = target.split ? split_.geometry_revision() : preview_.geometry_revision();
    HRESULT hr = focus_.validate(split_.running(), session_id(), current_geometry, target.target_revision);
    if (FAILED(hr) || target.view_revision != current_geometry) return mismatch;
    if (target.split && split_.published_geometry_revision() != current_geometry) return E_PENDING;
    hr = target.split ? split_.get_frame(target.session, 1000, 0, frame) : preview_.get_frame(frame, 1000, after);
    if (FAILED(hr)) return hr;
    const auto slot = target.split ? static_cast<unsigned int>(target.slot) : 0U;
    if (frame.width != target.frame_width || frame.height != target.frame_height || slot >= frame.source_count) return mismatch;
    const auto& source = frame.sources[slot];
    if (source.source_id != target.source_id || source.slot != target.slot) return mismatch;
    if (!source.sequence || source.sequence <= after) return E_PENDING;
    if (GetTickCount64()-source.received_tick > 1000) return HRESULT_FROM_WIN32(ERROR_TIMEOUT);
    hr = crop_frame(frame, target.roi, cropped);
    if (SUCCEEDED(hr)) { cropped.sequence = source.sequence; cropped.received_tick = source.received_tick; }
    return hr;
}

HRESULT AutoTuneSession::metrics(std::uint64_t expected_session, TuneClassification& classification, TuneReading& reading) {
    const HRESULT hr = ready(expected_session);
    if (FAILED(hr)) return hr;
    VideoFrame frame;
    const HRESULT copied = capture(focus_.snapshot(), 0, frame);
    if (FAILED(copied)) return copied;
    const auto pixels = sample_of(frame).pixels;
    classification = classify_tune_target(pixels, area(pixels));
    reading = measure_tune_target(pixels, area(pixels), classification);
    return S_OK;
}

HRESULT AutoTuneSession::start(std::uint64_t expected_session, std::shared_ptr<AutoTuneRequest>* request) try {
    if (!session_id()) return VFW_E_NOT_CONNECTED;
    if (expected_session != session_id()) return mismatch;
    if (busy() || driver_dialog_) return busy_error;
    const HRESULT hr = ready(expected_session);
    if (FAILED(hr)) return hr;
    const auto selected = focus_.snapshot();
    VideoFrame frame;
    const HRESULT copied = capture(selected, 0, frame);
    if (FAILED(copied)) return copied;
    auto ticket = std::make_shared<AutoTuneRequest>();
    auto* preview = camera(selected);
    DriverCamera driver(preview);
    target_ = selected;
    camera_session_ = preview->session_id();
    search_.start(driver, sample_of(frame), GetTickCount64());
    new_save_overrides_ = {};
    ticket->sequence = ++request_sequence_;
    request_ = std::move(ticket);
    if (request) *request = request_;
    ambient_changed_ = false;
    return S_OK;
} catch (const std::bad_alloc&) { return E_OUTOFMEMORY; }

void AutoTuneSession::settle() {
    if (!request_ || request_->status != E_PENDING || busy()) return;
    switch (search_.status()) {
    case TuneStatus::Cancelled: request_->status = HRESULT_FROM_WIN32(ERROR_CANCELLED); break;
    case TuneStatus::TimedOut: request_->status = HRESULT_FROM_WIN32(ERROR_TIMEOUT); break;
    case TuneStatus::RestoreFailed: request_->status = kAutoTuneRestoreError; break;
    case TuneStatus::Complete: request_->status = S_OK; break;
    default: return;
    }
    const auto& result = search_.result();
    auto* preview = camera(target_);
    if (preview && preview->session_id() != camera_session_) preview = nullptr;
    if (FAILED(request_->status)) {
        if (preview) {
            auto restored = new_save_overrides_;
            for (std::size_t i = 0; i < kTuneProperties; ++i) {
                restored[i] = restored[i] && same_tune_control(result.original[i], result.final[i]);
            }
            request_->save_status = persist(*preview, result.original, restored);
        }
        return;
    }
    if (preview) {
        for (std::size_t i = 0; i < kTuneProperties; ++i) {
            if (new_save_overrides_[i] && !result.changed[i]) preview->control_save_overrides().erase(control_kind(i), property_ids[i]);
        }
    }
    request_->result = result;
    undo_ = undo_state(preview, std::move(target_), camera_session_, result.original);
    ambient_target_ = {};
    ambient_changed_ = false;
    if (result.classification.mode == TuneMode::TestCard && result.after.bands[4].present) {
        ambient_target_ = undo_.target;
        ambient_classification_ = result.classification;
        ambient_black_ = result.after.bands[4].mean_luma;
        ambient_tick_ = GetTickCount64();
    }
}

void AutoTuneSession::cancel(TuneStatus status) {
    if (!busy()) return;
    auto* preview = camera(target_);
    DriverCamera driver(preview && preview->session_id() == camera_session_ ? preview : nullptr);
    search_.cancel(driver, status);
    settle();
}

void AutoTuneSession::tick() try {
    const auto now = GetTickCount64();
    if (!busy()) { monitor_ambient(now); return; }
    auto* preview = camera(target_);
    const auto geometry = target_.split ? split_.geometry_revision() : preview_.geometry_revision();
    if (!preview || preview->session_id() != camera_session_ || FAILED(preview_status(*preview)) ||
        FAILED(focus_.validate(target_.split, session_id(), geometry, target_.target_revision))) {
        cancel();
        return;
    }
    TuneSaveProtection protection{search_.result().original, new_save_overrides_};
    DriverCamera driver(preview, [this](std::uint64_t after, VideoFrame& frame) { return capture(target_, after, frame); }, &protection);
    search_.tick(driver, now);
    settle();
} catch (const std::bad_alloc&) { cancel(); }

bool AutoTuneSession::applied() const {
    const auto* source = camera(undo_.target);
    return source && undo_.matches(session_id(), source->session_id());
}

bool AutoTuneSession::can_undo() const { return !busy() && !driver_dialog_ && applied(); }

HRESULT AutoTuneSession::undo(std::uint64_t expected_session, AutoTuneUndoSummary* summary) try {
    if (summary) *summary = {};
    if (!session_id()) return VFW_E_NOT_CONNECTED;
    if (session_id() != expected_session) return mismatch;
    if (driver_dialog_ || (busy() && !summary)) return busy_error;
    if (busy()) {
        cancel();
        const auto& result = search_.result();
        auto* preview = camera(target_);
        undo_ = undo_state(preview, std::move(target_), camera_session_, result.original);
        request_.reset();
    }
    if (!can_undo()) return not_found;
    auto& preview = *camera(undo_.target);
    DriverCamera driver(&preview);
    const HRESULT hr = undo_.restore(driver, [&](const TuneSettings& settings, const auto& save) {
        return persist(preview, settings, save);
    }, summary);
    if (SUCCEEDED(hr)) {
        ambient_target_ = {};
        ambient_changed_ = false;
        request_.reset();
    }
    return hr;
} catch (const std::bad_alloc&) { return E_OUTOFMEMORY; }

void AutoTuneSession::monitor_ambient(std::uint64_t now) {
    if (!monitor_ || !ambient_target_.active || now-ambient_tick_ < 5000) return;
    ambient_tick_ = now;
    ambient_changed_ = false;
    if (FAILED(ready(ambient_target_.session))) return;
    VideoFrame frame;
    if (FAILED(capture(ambient_target_, 0, frame))) return;
    const auto pixels = sample_of(frame).pixels;
    const auto classification = classify_tune_target(pixels, area(pixels));
    if (!classification.mask || !ambient_classification_.mask) return;
    const auto& current_mask = classification.mask->labels;
    const auto& baseline_mask = ambient_classification_.mask->labels;
    if (current_mask.size() != baseline_mask.size()) return;
    std::size_t original_black = 0, overlapping_black = 0;
    for (std::size_t i = 0; i < baseline_mask.size(); ++i) {
        if (baseline_mask[i] != 4) continue;
        ++original_black;
        if (current_mask[i] == 4) ++overlapping_black;
    }
    if (overlapping_black*10 < original_black*7) return;
    const auto current = measure_tune_target(pixels, area(pixels), ambient_classification_).bands.back().mean_luma;
    ambient_changed_ = std::abs(current-ambient_black_) > (std::max)(3.0, 0.30*ambient_black_);
}

std::string auto_tune_metrics_json(const TuneClassification& classification, const TuneReading& reading) {
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << std::boolalpha << std::setprecision(8);
    metrics_json(out, classification, reading);
    return out.str();
}

std::string auto_tune_result_json(const AutoTuneRequest& request) {
    const auto& r = request.result;
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << std::boolalpha << std::setprecision(8) << "{\"mode\":\"" << mode_name(r.classification.mode)
        << "\",\"before_score\":" << r.before_score << ",\"after_score\":" << r.after_score
        << ",\"improved\":" << r.improved << ",\"writes\":" << r.writes << ",\"save_hresult\":\"0x" << std::hex
        << static_cast<unsigned long>(request.save_status) << std::dec << "\",\"original\":";
    settings_json(out, r.original);
    out << ",\"final\":";
    settings_json(out, r.final);
    out << ",\"before\":";
    metrics_json(out, r.classification, r.before);
    out << ",\"after\":";
    metrics_json(out, r.classification, r.after);
    out << ",\"skipped\":[";
    bool first = true;
    for (std::size_t i = 0; i < kTuneProperties; ++i) if (r.skipped[i]) {
        if (!first) out << ',';
        out << '"' << tune_property_name(static_cast<TuneProperty>(i)) << '"';
        first = false;
    }
    out << "],\"hints\":[";
    first = true;
    const auto hint = [&](const char* text) { if (!first) out << ','; out << '"' << text << '"'; first = false; };
    if (r.classification.mode == TuneMode::Generic) hint("no_ambient_reference");
    if (r.unstable) hint("changing_content_use_static_image_or_testcard");
    if (blue_cast(r)) hint("green_band_blue_cast");
    if (clipping_at_exposure_min(r)) hint("clipping_at_minimum_exposure");
    if (!r.improved) hint("original_settings_retained");
    if (FAILED(request.save_status)) hint("settings_save_failed");
    out << "]}";
    return out.str();
}

const wchar_t* auto_tune_progress(TuneStage stage) {
    constexpr std::array<const wchar_t*, 9> stages{{L"Measuring original settings", L"Testing manual exposure and white balance",
        L"Scanning brightness", L"Refining brightness", L"Tuning white balance", L"Checking contrast", L"Checking gamma",
        L"Rechecking brightness", L"Auto tune complete"}};
    return localize_ui_text(stages[static_cast<std::size_t>(stage)]);
}

std::wstring auto_tune_result_text(const AutoTuneRequest& request) {
    if (FAILED(request.status)) {
        const auto* message = request.status == kAutoTuneRestoreError ? L"The camera did not confirm its restored settings." :
            request.status == HRESULT_FROM_WIN32(ERROR_TIMEOUT) ? L"Auto tune timed out. Original settings restored." :
            L"Auto tune cancelled. Original settings restored.";
        return localize_ui_text(message);
    }
    const auto& r = request.result;
    std::wostringstream out;
    out << std::fixed << std::setprecision(2) << mode_label(r.classification.mode) << L"   " << localize_ui_text(L"Score")
        << L" " << r.before_score << L" → " << r.after_score << L"\r\n";
    auto label = [&](const wchar_t* text) { out << localize_ui_text(text); };
    auto setting = [&](const TuneControl& p) {
        if (!p.available) { label(L"Unavailable"); return; }
        out << p.value << L" (";
        label(p.automatic ? L"Auto" : L"Manual");
        out << L')';
    };
    for (std::size_t i = 0; i < kTuneProperties; ++i) {
        label(control_labels[i]); out << L"  "; setting(r.original[i]); out << L" → "; setting(r.final[i]);
        if (r.skipped[i] && r.original[i].available) { out << L"   "; label(L"Skipped by driver"); }
        out << L"\r\n";
    }
    if (r.classification.mode == TuneMode::LedScreen) {
        const auto& m = r.after.led;
        label(L"LED white clipping / dot contrast / green advantage");
        out << L"  " << m.clipping << L"% / " << m.dot << L" / " << m.green << L"\r\n";
    } else if (r.classification.mode == TuneMode::Generic) {
        const auto& m = r.after.overall;
        label(L"Peak / clipping / white clipping"); out << L"  " << m.peak << L" / " << 100*m.clipped << L"% / " << 100*m.clipped_white << L"%\r\n";
        label(L"Dynamic range / edge contrast / bright saturation");
        out << L"  " << m.luma99-m.luma01 << L" / " << m.local_contrast << L" / " << 100*m.bright_saturation << L"%\r\n";
        label(L"No test card. Ambient light monitoring is unavailable."); out << L"\r\n";
    } else {
        label(L"Color readings: peak / clipping / purity or white balance"); out << L"\r\n";
        for (std::size_t i = 0; i < kTuneBands; ++i) {
            const auto& m = r.after.bands[i];
            label(color_labels[i]); out << L"  ";
            if (!m.present) label(L"Outside selection");
            else if (i == 4) { label(L"Black mean / P99"); out << L"  " << m.mean_luma << L" / " << m.luma99; }
            else out << m.peak << L" / " << 100*m.clipped << L"% / " << 100*(i ? m.purity : m.white_balance) << L"%";
            out << L"\r\n";
        }
    }
    label(L"Detection before adjustment (B/G/R means)"); out << L"\r\n";
    for (std::size_t i = 0; i < kTuneBands; ++i) {
        label(color_labels[i]); out << L"  ";
        const auto& f = r.classification.features[i];
        if (f.present) {
            out << f.mean_bgr[0] << L" / " << f.mean_bgr[1] << L" / " << f.mean_bgr[2] << L"  " << 100*r.classification.coverage[i] << L"%  ";
            label(r.classification.matched[i] ? L"Matched" : L"Unmatched");
        } else label(L"Outside selection");
        out << L"\r\n";
    }
    if (r.unstable) { label(L"Content is changing. Use a static image or the test card for a more stable result."); out << L"\r\n"; }
    if (blue_cast(r)) {
        label(L"Blue/green ratio in the green band"); out << L"  " << r.after.bands[2].mean_bgr[0]/r.after.bands[2].mean_bgr[1] << L"\r\n";
    }
    if (clipping_at_exposure_min(r)) { label(L"Exposure is at its minimum and clipping remains. Shade the screen or lower its brightness."); out << L"\r\n"; }
    if (!r.improved) { label(L"Original settings retained."); out << L"\r\n"; }
    if (FAILED(request.save_status)) { label(L"Camera settings could not be saved."); out << L"\r\n"; }
    return out.str();
}
}
