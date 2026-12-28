#pragma once

#include "auto_tune.h"
#include "focus_target.h"
#include "split_capture.h"
#include <memory>
#include <string>

namespace tycapture {
inline constexpr HRESULT kAutoTuneRestoreError = HRESULT_FROM_WIN32(ERROR_WRITE_FAULT);

struct AutoTuneUndoSummary {
    unsigned restored = 0;
    unsigned failed = 0;
    HRESULT save_status = S_OK;
};

struct AutoTuneUndoState {
    FocusTargetSnapshot target{};
    std::uint64_t camera_session = 0;
    TuneSettings original{};
    std::array<bool, kTuneProperties> saved{};

    bool matches(std::uint64_t session, std::uint64_t source_session) const {
        return target.active && target.session == session && camera_session && camera_session == source_session;
    }

    template<class Persist>
    HRESULT restore(TuneCamera& camera, Persist persist, AutoTuneUndoSummary* summary) {
        TuneSettings current{};
        std::array<bool, kTuneProperties> attempted{};
        auto save = saved;
        auto pending_save = saved;
        HRESULT hr = S_OK;
        for (std::size_t i = 0; i < kTuneProperties; ++i) {
            if (!original[i].available) continue;
            const auto property = static_cast<TuneProperty>(i);
            current[i] = camera.read(property);
            bool restored = same_tune_control(original[i], current[i]);
            if (!restored && current[i].available) {
                attempted[i] = true;
                restored = camera.write(property, original[i].value, original[i].automatic) &&
                    same_tune_control(original[i], camera.read(property));
                pending_save[i] = true;
                save[i] = restored;
            }
            if (summary) {
                if (restored) ++summary->restored;
                else { ++summary->failed; save[i] = false; }
            } else if (!restored) {
                hr = kAutoTuneRestoreError;
                break;
            }
        }
        if (SUCCEEDED(hr)) hr = persist(original, save);
        // Dialog and Agent undo keep the existing all-or-nothing behavior.
        if (!summary && FAILED(hr)) {
            for (std::size_t i = 0; i < kTuneProperties; ++i) if (attempted[i]) {
                const auto property = static_cast<TuneProperty>(i);
                if (!camera.write(property, current[i].value, current[i].automatic) ||
                    !same_tune_control(current[i], camera.read(property))) hr = kAutoTuneRestoreError;
            }
        }
        if (summary) {
            summary->save_status = hr;
            if (summary->failed || FAILED(hr)) {
                // Retain only outstanding settings for the next undo attempt.
                saved = pending_save;
                if (SUCCEEDED(hr)) {
                    for (std::size_t i = 0; i < kTuneProperties; ++i) if (save[i]) saved[i] = false;
                    return kAutoTuneRestoreError;
                }
                return hr;
            }
        }
        if (SUCCEEDED(hr)) *this = {};
        return hr;
    }
};

struct AutoTuneRequest {
    std::uint64_t sequence = 0;
    HRESULT status = E_PENDING;
    HRESULT save_status = S_OK;
    TuneResult result{};
};

// The preview, target, driver, dialog and pipe all share the UI thread.
class AutoTuneSession {
public:
    AutoTuneSession(Preview& preview, SplitCapture& split, FocusTarget& focus)
        : preview_(preview), split_(split), focus_(focus) {}
    HRESULT ready(std::uint64_t expected_session) const;
    HRESULT metrics(std::uint64_t expected_session, TuneClassification& classification, TuneReading& reading);
    HRESULT start(std::uint64_t expected_session, std::shared_ptr<AutoTuneRequest>* request = nullptr);
    HRESULT undo(std::uint64_t expected_session, AutoTuneUndoSummary* summary = nullptr);
    void tick();
    void cancel(TuneStatus status = TuneStatus::Cancelled);
    bool busy() const { return search_.status() == TuneStatus::Running; }
    bool can_undo() const;
    bool applied() const;
    bool ambient_changed() const { return ambient_changed_; }
    bool monitor() const { return monitor_; }
    void set_monitor(bool enabled) { monitor_ = enabled; if (!enabled) ambient_changed_ = false; }
    void set_driver_dialog(bool open) { driver_dialog_ = open; }
    std::uint64_t session_id() const;
    TuneStage stage() const { return search_.stage(); }
    const TuneResult& live_result() const { return search_.result(); }
    const AutoTuneRequest* last_result() const { return request_.get(); }
private:
    Preview* camera(const FocusTargetSnapshot& target) const;
    HRESULT capture(const FocusTargetSnapshot& target, std::uint64_t after, VideoFrame& cropped) const;
    void settle();
    void monitor_ambient(std::uint64_t now);
    Preview& preview_;
    SplitCapture& split_;
    FocusTarget& focus_;
    AutoTuneSearch search_{};
    FocusTargetSnapshot target_{}, ambient_target_{};
    std::uint64_t camera_session_ = 0, ambient_tick_ = 0, request_sequence_ = 0;
    AutoTuneUndoState undo_;
    std::array<bool, kTuneProperties> new_save_overrides_{};
    TuneClassification ambient_classification_{};
    double ambient_black_ = 0;
    bool driver_dialog_ = false, monitor_ = true, ambient_changed_ = false;
    std::shared_ptr<AutoTuneRequest> request_;
};

std::string auto_tune_metrics_json(const TuneClassification& classification, const TuneReading& reading);
std::string auto_tune_result_json(const AutoTuneRequest& request);
std::wstring auto_tune_result_text(const AutoTuneRequest& request);
const wchar_t* auto_tune_progress(TuneStage stage);
}
