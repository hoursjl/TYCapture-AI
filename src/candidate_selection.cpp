#include "candidate_selection.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace tycapture {
namespace {
bool valid_sources(const std::shared_ptr<const VideoFrame>& frame, const std::vector<FocusTargetSnapshot>& regions) {
    if (!frame || regions.empty() || regions.size() > 4 || frame->width <= 0 || frame->height <= 0 ||
        frame->width > 16384 || frame->height > 16384 || frame->stride <= 0 ||
        static_cast<std::uint64_t>(frame->width) * 3 > static_cast<std::uint64_t>(frame->stride)) return false;
    const auto bytes = static_cast<std::uint64_t>(frame->stride) * frame->height;
    if (bytes > 256ULL * 1024 * 1024 || bytes > frame->pixels.size()) return false;
    const auto& first = regions.front();
    for (const auto& source : regions) {
        const auto& r = source.roi;
        if (!source.session || source.split != first.split || source.session != first.session ||
            source.view_revision != first.view_revision || source.frame_width != frame->width ||
            source.frame_height != frame->height || r.left < 0 || r.top < 0 || r.right > frame->width ||
            r.bottom > frame->height || r.right <= r.left || r.bottom <= r.top ||
            (source.split ? source.slot < 0 || source.slot > 3 : source.slot != -1) ||
            !std::isfinite(source.focus_x) || !std::isfinite(source.focus_y)) return false;
    }
    return true;
}

bool same_source(const FocusTargetSnapshot& a, const FocusTargetSnapshot& b) {
    return a.active == b.active && a.split == b.split && a.session == b.session &&
        a.target_revision == b.target_revision && a.view_revision == b.view_revision &&
        a.selection_sequence == b.selection_sequence && a.selection_received_utc == b.selection_received_utc &&
        a.frame_width == b.frame_width && a.frame_height == b.frame_height && a.slot == b.slot &&
        a.source_id == b.source_id && a.zoom_percent == b.zoom_percent && a.mirror == b.mirror &&
        a.focus_x == b.focus_x && a.focus_y == b.focus_y && a.reason == b.reason;
}

bool valid_candidate(const FocusCandidate& candidate, const std::vector<FocusTargetSnapshot>& regions) {
    if (!std::isfinite(candidate.score)) return false;
    const auto& r = candidate.target.roi;
    return std::any_of(regions.begin(), regions.end(), [&](const auto& source) {
        return same_source(candidate.target, source) && r.left >= source.roi.left && r.top >= source.roi.top &&
            r.right <= source.roi.right && r.bottom <= source.roi.bottom &&
            static_cast<std::int64_t>(r.right) - r.left >= 2 && static_cast<std::int64_t>(r.bottom) - r.top >= 2;
    });
}
}

HRESULT CandidateSelection::begin(std::shared_ptr<const VideoFrame> frame, std::vector<FocusTargetSnapshot> regions) {
    if (!valid_sources(frame, regions)) return E_INVALIDARG;
    if (generation_ == (std::numeric_limits<std::uint64_t>::max)())
        return HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
    input_.frame = std::move(frame);
    input_.regions = std::move(regions);
    input_.generation = ++generation_;
    result_ = {};
    result_.generation = generation_;
    active_ = pending_ = true;
    return S_OK;
}

void CandidateSelection::cancel() {
    active_ = pending_ = false;
    input_ = {};
    result_ = {};
}

bool CandidateSelection::active() const { return active_; }
bool CandidateSelection::pending() const { return pending_; }
const CandidateInput& CandidateSelection::input() const { return input_; }
const CandidateResult& CandidateSelection::result() const { return result_; }

bool CandidateSelection::accept(CandidateResult result) {
    if (!active_ || result.generation != input_.generation) return false;
    if (result.hr == E_PENDING || (SUCCEEDED(result.hr) &&
        (result.candidates.size() > 3 || !std::all_of(result.candidates.begin(), result.candidates.end(),
            [&](const auto& candidate) { return valid_candidate(candidate, input_.regions); })))) result.hr = E_INVALIDARG;
    if (FAILED(result.hr)) result.candidates.clear();
    result_ = std::move(result);
    pending_ = false;
    return true;
}

bool CandidateSelection::matches(bool split, std::uint64_t session, std::uint64_t geometry) const {
    return active_ && std::all_of(input_.regions.begin(), input_.regions.end(), [&](const auto& source) {
        return source.split == split && source.session == session && source.view_revision == geometry;
    });
}

int CandidateSelection::hit_test(POINT point, const RECT& display) const {
    if (!active_ || pending_ || FAILED(result_.hr) || display.right <= display.left || display.bottom <= display.top ||
        point.x < display.left || point.x >= display.right || point.y < display.top || point.y >= display.bottom) return -1;
    // Widen before subtraction: a display rectangle may span the entire LONG range.
    const auto width = static_cast<std::int64_t>(display.right) - display.left;
    const auto height = static_cast<std::int64_t>(display.bottom) - display.top;
    const auto x = (static_cast<std::int64_t>(point.x) - display.left) * input_.frame->width / width;
    const auto y = (static_cast<std::int64_t>(point.y) - display.top) * input_.frame->height / height;
    for (size_t i = 0; i < result_.candidates.size(); ++i) {
        const auto& r = result_.candidates[i].target.roi;
        if (x >= r.left && x < r.right && y >= r.top && y < r.bottom) return static_cast<int>(i);
    }
    return -1;
}

bool CandidateSelection::choose(size_t index, FocusTargetSnapshot& target) const {
    if (!active_ || pending_ || FAILED(result_.hr) || index >= result_.candidates.size()) return false;
    target = result_.candidates[index].target;
    return true;
}
}
