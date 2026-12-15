#include "focus_target.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <new>
#include <type_traits>
#include <utility>

namespace tycapture {
namespace {
constexpr std::uint64_t kFreshMs = 300, kLowQualityMs = 500;
constexpr auto kOverflow = HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
constexpr auto kMismatch = HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);
bool equal_rect(const RECT& a, const RECT& b) {
    return a.left == b.left && a.top == b.top && a.right == b.right && a.bottom == b.bottom;
}
bool valid_rect(const RECT& r, long width, long height) {
    return r.left >= 0 && r.top >= 0 && r.right <= width && r.bottom <= height &&
           r.right > r.left && r.bottom > r.top;
}
bool fresh(std::uint64_t tick, std::uint64_t now) { return tick <= now && now - tick < kFreshMs; }
bool valid_frame(const VideoFrame& f) {
    return f.sequence && f.width > 0 && f.height > 0 && f.stride > 0 &&
           static_cast<std::uint64_t>(f.width) * 3 <= static_cast<std::uint64_t>(f.stride) &&
           static_cast<std::uint64_t>(f.stride) * f.height <= f.pixels.size() &&
           f.source_count > 0 && f.source_count <= f.sources.size() &&
           f.source_canvas_width == f.width && f.source_canvas_height == f.height;
}
const VideoFrameSource* find_source(const VideoFrame& f, int slot) {
    if (f.source_count > f.sources.size()) return nullptr;
    const VideoFrameSource* found = nullptr;
    for (unsigned int i = 0; i < f.source_count; ++i) {
        if (!f.sources[i].sequence || f.sources[i].slot != slot) continue;
        if (found) return nullptr;
        found = &f.sources[i];
    }
    return found;
}
bool same_source(const VideoFrameSource& a, const VideoFrameSource& b) {
    return a.session == b.session && a.sequence == b.sequence && a.received_tick == b.received_tick &&
           a.received_utc == b.received_utc && a.view_revision == b.view_revision && a.source_id == b.source_id &&
           a.slot == b.slot && a.width == b.width && a.height == b.height && equal_rect(a.image_rect, b.image_rect);
}
bool same_binding(const TrackingBinding& a, const TrackingBinding& b) {
    return a.split == b.split && a.session == b.session && a.target_revision == b.target_revision &&
           a.view_revision == b.view_revision && a.frame_width == b.frame_width && a.frame_height == b.frame_height &&
           a.slot == b.slot && a.source_id == b.source_id && a.source_session == b.source_session &&
           a.source_view_revision == b.source_view_revision && equal_rect(a.source_image_rect, b.source_image_rect) &&
           equal_rect(a.initial_roi, b.initial_roi) && a.source_width == b.source_width && a.source_height == b.source_height;
}
// The worker additionally checks the immutable template and source-pixel limits.
bool acceptable(const TrackingObservation& o, const RECT& previous, const RECT& source, long width, long height) {
    if (!o.quality_passed || !std::isfinite(o.score) || !std::isfinite(o.ncc) || !std::isfinite(o.gray_stddev) ||
        o.score < 0.65 || o.score > 1 || o.ncc < 0.45 || o.ncc > 1 || o.gray_stddev < 3 || o.gray_stddev > 255 ||
        !valid_rect(o.roi, width, height)) return false;
    const double w = o.roi.right - o.roi.left, h = o.roi.bottom - o.roi.top;
    const double pw = previous.right - previous.left, ph = previous.bottom - previous.top;
    if (w < pw * 0.5 || w > pw * 2 || h < ph * 0.5 || h > ph * 2) return false;
    const double dx = (o.roi.left + static_cast<double>(o.roi.right) - previous.left - previous.right) * 0.5;
    const double dy = (o.roi.top + static_cast<double>(o.roi.bottom) - previous.top - previous.bottom) * 0.5;
    if (dx * dx + dy * dy > (pw * pw + ph * ph) * 0.25) return false;
    const double iw = (std::max)(0L, (std::min)(o.roi.right, source.right) - (std::max)(o.roi.left, source.left));
    const double ih = (std::max)(0L, (std::min)(o.roi.bottom, source.bottom) - (std::max)(o.roi.top, source.top));
    return iw * ih >= w * h * 0.8;
}
}

bool FocusTarget::advance_identity() {
    if (state_.target_revision == (std::numeric_limits<std::uint64_t>::max)()) {
        state_.active = false; state_.tracking_state = TrackingState::Invalidated; state_.reason = "revision_exhausted";
        return false;
    }
    ++state_.target_revision;
    return true;
}

bool FocusTarget::running_tracking() const {
    return state_.tracking_state == TrackingState::Initializing || state_.tracking_state == TrackingState::Tracking ||
           state_.tracking_state == TrackingState::Suspect;
}

HRESULT FocusTarget::select(FocusTargetSnapshot selected) {
    if (!selected.session || selected.frame_width <= 0 || selected.frame_height <= 0 ||
        !valid_rect(selected.roi, selected.frame_width, selected.frame_height) ||
        selected.roi.right - selected.roi.left < 2 || selected.roi.bottom - selected.roi.top < 2 ||
        (selected.split ? selected.slot < 0 || selected.slot > 3 : selected.slot != -1)) return E_INVALIDARG;
    if (state_.target_revision == (std::numeric_limits<std::uint64_t>::max)()) return kOverflow;
    selected.target_revision = state_.target_revision + 1;
    selected.position_revision = state_.position_revision;
    selected.tracking_generation = state_.tracking_generation;
    selected.tracking_sequence = selected.source_sequence = selected.source_received_tick = selected.source_received_utc = 0;
    selected.tracking_score = 0;
    selected.tracking_state = TrackingState::FixedRoi;
    selected.active = true; selected.reason.clear();
    state_ = std::move(selected);
    binding_ = {}; original_fixed_ = {};
    last_source_sequence_ = last_frame_sequence_ = last_result_tick_ = low_quality_tick_ = 0;
    consecutive_good_ = 0;
    return S_OK;
}

void FocusTarget::invalidate(const char* reason) {
    if (state_.tracking_state == TrackingState::Invalidated && !state_.active) return;
    state_.active = false; state_.tracking_state = TrackingState::Invalidated;
    if (advance_identity()) state_.reason = reason ? reason : "invalidated";
    consecutive_good_ = 0;
}
void FocusTarget::clear() { invalidate("cleared"); }
void FocusTarget::synchronize(bool split, std::uint64_t session, std::uint64_t geometry) {
    if (state_.tracking_state == TrackingState::Invalidated) return;
    if (state_.split != split || state_.session != session) invalidate("session_changed");
    else if (state_.view_revision != geometry) invalidate("view_changed");
}
void FocusTarget::synchronize_source(const VideoFrameSource& source) {
    if (!running_tracking()) return;
    if (source.slot != binding_.slot || source.source_id != binding_.source_id || source.session != binding_.source_session)
        invalidate("source_changed");
    else if (source.view_revision != binding_.source_view_revision || !equal_rect(source.image_rect, binding_.source_image_rect) ||
             source.width != binding_.source_width || source.height != binding_.source_height)
        invalidate("view_changed");
}
HRESULT FocusTarget::validate(bool split, std::uint64_t session, std::uint64_t geometry, std::uint64_t revision) const {
    if (revision != state_.target_revision || state_.split != split || state_.session != session ||
        state_.view_revision != geometry) return kMismatch;
    return state_.active ? S_OK : HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
}

bool FocusTarget::bound(const TrackingBinding& binding) const {
    return binding.target_revision == state_.target_revision && same_binding(binding, binding_);
}

HRESULT FocusTarget::begin_tracking(const VideoFrame& frame, std::uint64_t generation, std::uint64_t now, TrackingBinding& binding) {
    if (!state_.active || state_.tracking_state != TrackingState::FixedRoi) return VFW_E_WRONG_STATE;
    if (!generation || generation <= state_.tracking_generation || !valid_frame(frame) ||
        frame.width != state_.frame_width || frame.height != state_.frame_height) return E_INVALIDARG;
    if (state_.position_revision == (std::numeric_limits<std::uint64_t>::max)() ||
        state_.target_revision == (std::numeric_limits<std::uint64_t>::max)()) return kOverflow;
    const auto* source = find_source(frame, state_.slot);
    if (!source || !source->session || source->source_id.empty() || source->source_id != state_.source_id ||
        !source->view_revision || source->width <= 0 || source->height <= 0 ||
        !valid_rect(source->image_rect, frame.width, frame.height)) return kMismatch;
    if (!state_.split && (source->session != state_.session || source->view_revision != state_.view_revision ||
                         source->sequence != frame.sequence || source->received_tick != frame.received_tick ||
                         source->received_utc != frame.received_utc)) return kMismatch;
    if (!fresh(source->received_tick, now)) return HRESULT_FROM_WIN32(ERROR_TIMEOUT);
    const RECT& r = state_.roi; const RECT& image = source->image_rect;
    if (r.left < image.left || r.top < image.top || r.right > image.right || r.bottom > image.bottom ||
        static_cast<double>(r.right - r.left) * source->width / (image.right - image.left) < 16 ||
        static_cast<double>(r.bottom - r.top) * source->height / (image.bottom - image.top) < 16) return E_INVALIDARG;
    try {
        TrackingBinding next{state_.split, state_.session, state_.target_revision, state_.view_revision,
                             frame.width, frame.height, state_.slot, state_.source_id, source->session,
                             source->view_revision, source->image_rect, state_.roi, source->width, source->height};
        auto original = state_;
        next.target_revision = state_.target_revision + 1;
        auto output = next;
        std::string reason = "initializing";
        // Complete every allocating copy before committing either binding or live state.
        static_assert(std::is_nothrow_move_assignable_v<FocusTargetSnapshot>);
        static_assert(std::is_nothrow_move_assignable_v<TrackingBinding>);
        static_assert(std::is_nothrow_move_assignable_v<std::string>);
        original_fixed_ = std::move(original);
        binding_ = std::move(next); binding = std::move(output);
        ++state_.target_revision;
        state_.active = false; state_.tracking_state = TrackingState::Initializing; state_.reason = std::move(reason);
        state_.tracking_generation = generation; state_.tracking_sequence = state_.source_sequence = 0;
        state_.source_received_tick = source->received_tick; state_.source_received_utc = source->received_utc;
        state_.tracking_score = 0;
        last_source_sequence_ = source->sequence - 1; last_frame_sequence_ = frame.sequence - 1; low_quality_tick_ = 0;
        last_result_tick_ = now; consecutive_good_ = 0;
        return S_OK;
    } catch (const std::bad_alloc&) { return E_OUTOFMEMORY; }
}

HRESULT FocusTarget::restore_fixed(const TrackingBinding& binding, const char* reason) {
    if (!bound(binding)) return kMismatch;
    if (state_.tracking_state != TrackingState::Initializing) return VFW_E_WRONG_STATE;
    if (!advance_identity()) return kOverflow;
    // Restore geometry, never the old identity or position counters.
    state_.roi = original_fixed_.roi;
    state_.active = true; state_.tracking_state = TrackingState::FixedRoi;
    state_.reason = reason ? reason : "initialization_failed";
    state_.tracking_sequence = state_.source_sequence = state_.source_received_tick = state_.source_received_utc = 0;
    state_.tracking_score = 0;
    return S_OK;
}

void FocusTarget::lose(const char* reason) {
    state_.active = false; state_.tracking_state = TrackingState::Lost;
    if (advance_identity()) state_.reason = reason;
    consecutive_good_ = 0;
}
void FocusTarget::expire(std::uint64_t now) {
    if (!running_tracking()) return;
    if (!fresh(state_.source_received_tick, now) || !fresh(last_result_tick_, now)) lose("tracking_timeout");
    else if (state_.tracking_state == TrackingState::Suspect &&
             (now < low_quality_tick_ || now - low_quality_tick_ >= kLowQualityMs)) lose("low_quality_timeout");
}

HRESULT FocusTarget::apply_tracking(const TrackingAnalyzedResult& result, std::uint64_t now) {
    expire(now);
    if (!bound(result.binding) || result.generation != state_.tracking_generation) return kMismatch;
    if (!running_tracking()) return VFW_E_WRONG_STATE;
    if (!result.frame || !valid_frame(*result.frame) || result.frame->width != binding_.frame_width ||
        result.frame->height != binding_.frame_height) return E_INVALIDARG;
    const auto* source = find_source(*result.frame, binding_.slot);
    if (!source || !same_source(*source, result.source) || source->session != binding_.source_session ||
        source->view_revision != binding_.source_view_revision || source->source_id != binding_.source_id ||
        !equal_rect(source->image_rect, binding_.source_image_rect) || source->width != binding_.source_width ||
        source->height != binding_.source_height) return kMismatch;
    if (!state_.split && (source->sequence != result.frame->sequence || source->received_tick != result.frame->received_tick ||
                         source->received_utc != result.frame->received_utc)) return kMismatch;
    if (!fresh(source->received_tick, now) || !fresh(result.completed_tick, now) ||
        result.completed_tick < source->received_tick || result.completed_tick < last_result_tick_) return HRESULT_FROM_WIN32(ERROR_TIMEOUT);
    if (source->sequence <= last_source_sequence_ || result.frame->sequence <= last_frame_sequence_ ||
        source->received_tick < state_.source_received_tick) return kMismatch;
    const bool good = acceptable(result.observation, state_.roi, source->image_rect, state_.frame_width, state_.frame_height);
    const bool accept_position = good && (state_.tracking_state != TrackingState::Suspect || consecutive_good_ >= 1);
    if (accept_position && state_.position_revision == (std::numeric_limits<std::uint64_t>::max)()) {
        invalidate("position_revision_exhausted"); return kOverflow;
    }
    last_source_sequence_ = source->sequence; last_frame_sequence_ = result.frame->sequence;
    last_result_tick_ = result.completed_tick;
    state_.tracking_sequence = result.frame->sequence; state_.source_sequence = source->sequence;
    state_.source_received_tick = source->received_tick; state_.source_received_utc = source->received_utc;
    state_.tracking_score = std::isfinite(result.observation.score) ? result.observation.score : 0;
    if (!good) {
        consecutive_good_ = 0;
        if (state_.tracking_state != TrackingState::Initializing) {
            if (state_.tracking_state != TrackingState::Suspect) low_quality_tick_ = result.completed_tick;
            state_.tracking_state = TrackingState::Suspect;
        }
        state_.active = false;
        state_.reason = result.observation.reason.empty() ? "low_quality" : result.observation.reason;
        return S_FALSE;
    }
    if (!accept_position) { ++consecutive_good_; state_.reason = "checking"; return S_FALSE; }
    ++state_.position_revision;
    state_.roi = result.observation.roi;
    state_.active = true; state_.tracking_state = TrackingState::Tracking; state_.reason.clear();
    consecutive_good_ = 0; low_quality_tick_ = 0;
    return S_OK;
}

HRESULT FocusTarget::validate_tracking(const TrackingBinding& binding, std::uint64_t generation, std::uint64_t now) const {
    if (!bound(binding) || generation != state_.tracking_generation) return kMismatch;
    if (!state_.active || state_.tracking_state != TrackingState::Tracking) return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
    if (!fresh(state_.source_received_tick, now) || !fresh(last_result_tick_, now)) return HRESULT_FROM_WIN32(ERROR_TIMEOUT);
    return S_OK;
}
HRESULT FocusTarget::validate_tracking(const TrackingAnalyzedResult& result, std::uint64_t now, std::uint64_t max_age_ms) const {
    const HRESULT hr = validate_tracking(result.binding, result.generation, now);
    if (FAILED(hr)) return hr;
    if (!result.frame || !valid_frame(*result.frame) || result.frame->width != binding_.frame_width ||
        result.frame->height != binding_.frame_height) return E_INVALIDARG;
    const auto* source = find_source(*result.frame, binding_.slot);
    if (!source || !same_source(*source, result.source) || source->session != binding_.source_session ||
        source->view_revision != binding_.source_view_revision || source->source_id != binding_.source_id ||
        source->width != binding_.source_width || source->height != binding_.source_height ||
        !equal_rect(source->image_rect, binding_.source_image_rect)) return kMismatch;
    if (!state_.split && (source->sequence != result.frame->sequence || source->received_tick != result.frame->received_tick ||
                         source->received_utc != result.frame->received_utc)) return kMismatch;
    // Freshness belongs to this captured encode, not the latest accepted position.
    if (!fresh(source->received_tick, now) || now - source->received_tick > max_age_ms ||
        !fresh(result.completed_tick, now) || result.completed_tick < source->received_tick) return HRESULT_FROM_WIN32(ERROR_TIMEOUT);
    if (!acceptable(result.observation, result.observation.roi, source->image_rect, state_.frame_width, state_.frame_height))
        return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
    return S_OK;
}
HRESULT FocusTarget::stop_tracking(std::uint64_t now) {
    expire(now);
    if (state_.tracking_state != TrackingState::Tracking || !state_.active) return VFW_E_WRONG_STATE;
    if (!advance_identity()) return kOverflow;
    state_.tracking_state = TrackingState::FixedRoi; state_.reason.clear();
    state_.tracking_score = 0;
    state_.tracking_sequence = state_.source_sequence = state_.source_received_tick = state_.source_received_utc = 0;
    return S_OK;
}
}
