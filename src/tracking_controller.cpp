#include "tracking_controller.h"
#include <limits>
#include <new>
#include <type_traits>
#include <utility>

namespace tycapture {
namespace {
constexpr auto kMismatch = HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);
constexpr auto kTimeout = HRESULT_FROM_WIN32(ERROR_TIMEOUT);
bool same_rect(const RECT& a, const RECT& b) { return EqualRect(&a,&b) != FALSE; }
bool same_source_geometry(const VideoFrameSource& a, const VideoFrameSource& b) {
    return a.slot == b.slot && a.source_id == b.source_id && a.session == b.session &&
           a.view_revision == b.view_revision && a.width == b.width && a.height == b.height && same_rect(a.image_rect,b.image_rect);
}
bool valid_source(const VideoFrameSource& s, const FocusTargetSnapshot& t) {
    return s.sequence && s.session && s.view_revision && s.slot == t.slot && s.source_id == t.source_id &&
           s.width > 0 && s.height > 0 && s.image_rect.left >= 0 && s.image_rect.top >= 0 &&
           s.image_rect.right <= t.frame_width && s.image_rect.bottom <= t.frame_height &&
           s.image_rect.right > s.image_rect.left && s.image_rect.bottom > s.image_rect.top &&
           (t.split || (s.session == t.session && s.view_revision == t.view_revision));
}
const VideoFrameSource* source_for(const VideoFrame& f, int slot) {
    if (!f.sequence || f.width <= 0 || f.height <= 0 || f.stride <= 0 ||
        static_cast<std::uint64_t>(f.width)*3 > static_cast<std::uint64_t>(f.stride) ||
        static_cast<std::uint64_t>(f.stride)*f.height > f.pixels.size() ||
        f.source_canvas_width != f.width || f.source_canvas_height != f.height ||
        !f.source_count || f.source_count > f.sources.size()) return nullptr;
    const VideoFrameSource* source = nullptr;
    for (unsigned i=0;i<f.source_count;++i) if (f.sources[i].slot == slot && f.sources[i].sequence) {
        if (source) return nullptr;
        source = &f.sources[i];
    }
    return source;
}
bool fresh(std::uint64_t tick, std::uint64_t now) { return tick <= now && now-tick < 300; }
}
TrackingController::TrackingController(FocusTarget& target, TrackingBackendFactory factory, TrackingClock clock)
    : target_(target), worker_(std::move(factory),std::move(clock)) {}
TrackingController::~TrackingController() { request_close(); }
bool TrackingController::ready() const { return phase_ == Phase::Ready && current(); }
bool TrackingController::preparing() const { return phase_ == Phase::Preparing && current(); }
bool TrackingController::blocks_candidate_analysis() const {
    return phase_ == Phase::Preparing || phase_ == Phase::Ready || phase_ == Phase::Initializing || phase_ == Phase::Running ||
           worker_.stats().busy;
}
bool TrackingController::current() const {
    const auto& s = target_.snapshot();
    if (phase_ == Phase::Preparing || phase_ == Phase::Ready)
        return s.active && s.tracking_state == TrackingState::FixedRoi && s.target_revision == requested_.target_revision &&
               s.session == requested_.session && s.view_revision == requested_.view_revision && s.split == requested_.split &&
               s.slot == requested_.slot && s.source_id == requested_.source_id && s.frame_width == requested_.frame_width &&
               s.frame_height == requested_.frame_height;
    if (phase_ == Phase::Initializing || phase_ == Phase::Running)
        return s.target_revision == binding_.target_revision && s.tracking_generation == generation_ &&
               (s.tracking_state == TrackingState::Initializing || s.tracking_state == TrackingState::Tracking || s.tracking_state == TrackingState::Suspect);
    return false;
}
HRESULT TrackingController::prepare(const VideoFrameSource& source) {
    if (phase_ != Phase::Idle) return VFW_E_WRONG_STATE;
    const auto& selected = target_.snapshot();
    if (!selected.active || selected.tracking_state != TrackingState::FixedRoi) return VFW_E_WRONG_STATE;
    if (!valid_source(source,selected)) return kMismatch;
    const auto floor = (std::max)(generation_,selected.tracking_generation);
    if (floor == (std::numeric_limits<std::uint64_t>::max)()) return HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
    try {
        requested_ = selected; requested_source_ = source;
        const auto next = floor+1;
        const auto hr = worker_.prepare(next);
        if (FAILED(hr)) return last_error_ = hr;
        generation_ = next; phase_ = Phase::Preparing; last_error_ = S_OK;
        preview_.reset(); accepted_.reset(); last_source_sequence_ = last_frame_sequence_ = 0;
        return S_OK;
    } catch (const std::bad_alloc&) { return last_error_ = E_OUTOFMEMORY; }
}
HRESULT TrackingController::begin(const VideoFrame& frame, std::uint64_t now) {
    if (!ready()) return VFW_E_WRONG_STATE;
    const auto* source = source_for(frame,requested_.slot);
    if (!source || frame.width != requested_.frame_width || frame.height != requested_.frame_height ||
        !same_source_geometry(*source,requested_source_)) {
        abandon(kMismatch,"source_changed",false); target_.invalidate("source_changed"); return kMismatch;
    }
    if (!fresh(source->received_tick,now)) return kTimeout;
    try {
        // Always copy into private storage; callers may still own mutable pixel aliases.
        auto owned = std::make_shared<const VideoFrame>(frame);
        auto hr = target_.begin_tracking(*owned,generation_,now,binding_);
        // Failed admission consumes this request while preserving its fixed ROI.
        if (FAILED(hr)) { abandon(hr,"initialization_failed",false); return hr; }
        phase_ = Phase::Initializing;
        hr = worker_.initialize(generation_,std::move(owned),binding_);
        if (FAILED(hr)) { abandon(hr,"initialization_failed",true); return hr; }
        last_source_sequence_ = source->sequence; last_frame_sequence_ = frame.sequence;
        return S_OK;
    } catch (const std::bad_alloc&) {
        abandon(E_OUTOFMEMORY,"out_of_memory",phase_ == Phase::Initializing); return E_OUTOFMEMORY;
    } catch (...) { abandon(E_FAIL,"initialization_failed",phase_ == Phase::Initializing); return E_FAIL; }
}
HRESULT TrackingController::submit(const VideoFrame& frame, std::uint64_t now) {
    return submit_input(frame,now,{});
}
HRESULT TrackingController::submit_exclusive(std::unique_ptr<VideoFrame> frame, std::uint64_t now) {
    if (!frame) return E_INVALIDARG;
    const auto* input=frame.get();
    return submit_input(*input,now,std::move(frame));
}
HRESULT TrackingController::submit_input(const VideoFrame& frame,std::uint64_t now,std::unique_ptr<VideoFrame> exclusive) {
    if (phase_ != Phase::Initializing && phase_ != Phase::Running) return VFW_E_WRONG_STATE;
    target_.expire(now);
    if (!current()) { abandon(kMismatch,"tracking_invalidated",false); return kMismatch; }
    const auto* source = source_for(frame,binding_.slot);
    if (!source || frame.width != binding_.frame_width || frame.height != binding_.frame_height ||
        !same_source_geometry(*source,requested_source_) ||
        (!binding_.split && (source->sequence != frame.sequence || source->received_tick != frame.received_tick || source->received_utc != frame.received_utc))) {
        target_.invalidate("source_changed"); abandon(kMismatch,"source_changed",false); return kMismatch;
    }
    if (!fresh(source->received_tick,now)) return kTimeout;
    if (source->sequence <= last_source_sequence_ || frame.sequence <= last_frame_sequence_) return S_FALSE;
    try {
        // Freeze metadata before transfer; worker failure may release storage immediately.
        const VideoFrameSource selected=*source;
        const auto sequence=frame.sequence;
        std::shared_ptr<const VideoFrame> owned=exclusive ? std::shared_ptr<const VideoFrame>(std::move(exclusive)) :
            std::make_shared<const VideoFrame>(frame);
        const HRESULT hr = worker_.submit(generation_,std::move(owned),selected);
        if (hr == S_OK) { last_source_sequence_ = selected.sequence; last_frame_sequence_ = sequence; }
        else if (hr == HRESULT_FROM_WIN32(ERROR_BUSY)) return S_FALSE;
        else if (FAILED(hr)) abandon(hr,"worker_failed",false);
        return hr;
    } catch (const std::bad_alloc&) { abandon(E_OUTOFMEMORY,"out_of_memory",false); return E_OUTOFMEMORY; }
      catch (...) { abandon(E_FAIL,"worker_failed",false); return E_FAIL; }
}
void TrackingController::abandon(HRESULT status, const char* reason, bool restore) {
    worker_.cancel(); preview_.reset(); accepted_.reset(); last_error_ = status;
    if (restore && current()) {
        if (FAILED(target_.restore_fixed(binding_,reason))) target_.invalidate(reason);
    }
    else if ((phase_ == Phase::Initializing || phase_ == Phase::Running) && current()) target_.invalidate(reason);
    if (phase_ != Phase::Closed) phase_ = Phase::Idle;
}
void TrackingController::poll(std::uint64_t now) {
    if (phase_ == Phase::Idle || phase_ == Phase::Closed) return;
    try {
        target_.expire(now);
        if (!current()) { abandon(kMismatch,"tracking_invalidated",false); return; }
        TrackingWorkEvent event;
        if (!worker_.poll(event) || event.generation != generation_) return;
        if (event.kind == TrackingWorkKind::Failed) {
            abandon(event.status,"initialization_failed",phase_ == Phase::Initializing); return;
        }
        if (event.kind == TrackingWorkKind::Prepared) {
            if (phase_ == Phase::Preparing) phase_ = Phase::Ready;
            return;
        }
        if (!event.analyzed || (phase_ != Phase::Initializing && phase_ != Phase::Running)) {
            abandon(E_FAIL,"worker_failed",false); return;
        }
        // Prepare state and publication together; allocation failure leaves live state unchanged.
        auto next_target = target_;
        const auto hr = next_target.apply_tracking(*event.analyzed,now);
        std::shared_ptr<const TrackingAcceptedPair> next_accepted;
        if (hr == S_OK) {
            auto accepted = std::make_shared<TrackingAcceptedPair>();
            accepted->analyzed = *event.analyzed; accepted->snapshot = next_target.snapshot();
            next_accepted = std::move(accepted);
        }
        static_assert(std::is_nothrow_move_assignable_v<FocusTarget>);
        target_ = std::move(next_target);
        accepted_ = std::move(next_accepted);
        const auto ack = worker_.acknowledge(event.generation,event.analyzed->source.sequence,hr == S_OK);
        if (FAILED(hr) || FAILED(ack) || (event.kind == TrackingWorkKind::Initialized && hr != S_OK)) {
            abandon(FAILED(hr)?hr:FAILED(ack)?ack:E_FAIL,"initialization_failed",phase_ == Phase::Initializing); return;
        }
        preview_ = std::move(event.analyzed); phase_ = Phase::Running;
    } catch (const std::bad_alloc&) { abandon(E_OUTOFMEMORY,"out_of_memory",phase_ == Phase::Initializing); }
      catch (...) { abandon(E_FAIL,"worker_failed",phase_ == Phase::Initializing); }
}
void TrackingController::cancel(const char* reason) { abandon(HRESULT_FROM_WIN32(ERROR_CANCELLED),reason,false); }
HRESULT TrackingController::stop_and_fix(std::uint64_t now) {
    const auto hr = target_.stop_tracking(now);
    if (hr == S_OK) abandon(S_OK,"stopped",false);
    return hr;
}
void TrackingController::request_close() {
    if (phase_ == Phase::Closed) return;
    cancel("tracking_closed"); phase_ = Phase::Closed; worker_.request_close();
}
HRESULT TrackingController::acquire_target(std::uint64_t now, std::uint64_t max_age_ms, std::shared_ptr<const TrackingTargetLease>& lease) {
    lease.reset();
    if (!encode_.expired()) return HRESULT_FROM_WIN32(ERROR_BUSY);
    if (!accepted_) return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
    const auto hr = target_.validate_tracking(accepted_->analyzed,now,max_age_ms);
    if (FAILED(hr)) return hr;
    try {
        auto next = std::make_shared<TrackingTargetLease>(); next->pair = accepted_; lease = std::move(next); encode_ = lease; return S_OK;
    } catch (const std::bad_alloc&) { return E_OUTOFMEMORY; }
}
HRESULT TrackingController::validate_target(const TrackingTargetLease& lease, std::uint64_t now, std::uint64_t max_age_ms) const {
    if (!lease.pair) return E_INVALIDARG;
    return target_.validate_tracking(lease.pair->analyzed,now,max_age_ms);
}
}
