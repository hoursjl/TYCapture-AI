#include "subject_mask.h"
#include <algorithm>
#include <cmath>
#include <new>
#include <utility>

namespace tycapture {
namespace {
constexpr int kMaxSide = 512;
constexpr size_t kMaxProposals = 144;
constexpr HRESULT kCancelled = HRESULT_FROM_WIN32(ERROR_CANCELLED);

bool interrupted(const CandidateCancelled& cancelled) { return cancelled && cancelled(); }

bool dimensions(int width, int height, size_t& count) {
    if (width < 2 || height < 2 || width > kMaxSide || height > kMaxSide) return false;
    count = static_cast<size_t>(width) * static_cast<size_t>(height);
    return true;
}

bool suitable_area(size_t area, size_t count) {
    return area * 100 >= count && area * 1000 <= count * 985;
}

bool same_rect(const RECT& a, const RECT& b) {
    return a.left == b.left && a.top == b.top && a.right == b.right && a.bottom == b.bottom;
}

bool same_source(const FocusTargetSnapshot& a, const FocusTargetSnapshot& b) {
    return a.slot == b.slot && a.source_id == b.source_id && a.session == b.session &&
        a.view_revision == b.view_revision && same_rect(a.roi, b.roi);
}

bool same_metadata(const FocusTargetSnapshot& a, const FocusTargetSnapshot& b) {
    return a.active == b.active && a.split == b.split && a.target_revision == b.target_revision &&
        a.selection_sequence == b.selection_sequence && a.selection_received_utc == b.selection_received_utc &&
        a.frame_width == b.frame_width && a.frame_height == b.frame_height &&
        a.zoom_percent == b.zoom_percent && a.mirror == b.mirror && a.focus_x == b.focus_x &&
        a.focus_y == b.focus_y && a.reason == b.reason;
}

bool valid_source(const FocusTargetSnapshot& s) {
    const auto& r = s.roi;
    return s.session != 0 && s.frame_width >= 2 && s.frame_height >= 2 &&
        s.frame_width <= 16384 && s.frame_height <= 16384 && r.left >= 0 && r.top >= 0 &&
        r.right <= s.frame_width && r.bottom <= s.frame_height && r.right > r.left && r.bottom > r.top &&
        r.right - r.left >= 2 && r.bottom - r.top >= 2 &&
        (s.split ? s.slot >= 0 && s.slot <= 3 : s.slot == -1) &&
        std::isfinite(s.focus_x) && std::isfinite(s.focus_y);
}

HRESULT validate_region(const SubjectRegion& region, const CandidateCancelled& cancelled) {
    size_t count = 0;
    if (!dimensions(region.width, region.height, count) || region.mask.size() != count ||
        !std::isfinite(region.score) || region.score < 0 || region.score > 1 ||
        !std::isfinite(region.area_fraction)) return E_INVALIDARG;
    RECT bounds{region.width, region.height, 0, 0};
    size_t area = 0;
    for (int y = 0; y < region.height; ++y) {
        if (interrupted(cancelled)) return kCancelled;
        for (int x = 0; x < region.width; ++x) {
            const auto value = region.mask[static_cast<size_t>(y) * region.width + x];
            if (value > 1) return E_INVALIDARG;
            if (!value) continue;
            ++area;
            bounds.left = (std::min)(bounds.left, static_cast<long>(x));
            bounds.top = (std::min)(bounds.top, static_cast<long>(y));
            bounds.right = (std::max)(bounds.right, static_cast<long>(x + 1));
            bounds.bottom = (std::max)(bounds.bottom, static_cast<long>(y + 1));
        }
    }
    if (!suitable_area(area, count) || !same_rect(bounds, region.bounds) ||
        std::abs(region.area_fraction - static_cast<double>(area) / count) > 1e-12) return E_INVALIDARG;
    return S_OK;
}

HRESULT duplicate_mask(const SubjectRegion& a, const SubjectRegion& b,
                       const CandidateCancelled& cancelled, bool& duplicate) {
    size_t intersection = 0, united = 0;
    for (size_t i = 0; i < a.mask.size(); ++i) {
        if ((i & 255) == 0 && interrupted(cancelled)) return kCancelled;
        intersection += a.mask[i] && b.mask[i];
        united += a.mask[i] || b.mask[i];
    }
    duplicate = intersection * 5 > united * 4;
    return S_OK;
}

RECT mapped_roi(const SubjectProposal& proposal) {
    const auto& region = proposal.region;
    const auto& roi = proposal.source.roi;
    const auto left = (std::max)(0L, region.bounds.left - 2);
    const auto top = (std::max)(0L, region.bounds.top - 2);
    const auto right = (std::min)(static_cast<long>(region.width), region.bounds.right + 2);
    const auto bottom = (std::min)(static_cast<long>(region.height), region.bounds.bottom + 2);
    const auto width = static_cast<std::int64_t>(roi.right) - roi.left;
    const auto height = static_cast<std::int64_t>(roi.bottom) - roi.top;
    // Expand in analysis pixels before floor/ceil mapping into the source ROI.
    return {
        roi.left + static_cast<long>(left * width / region.width),
        roi.top + static_cast<long>(top * height / region.height),
        roi.left + static_cast<long>((right * width + region.width - 1) / region.width),
        roi.top + static_cast<long>((bottom * height + region.height - 1) / region.height)};
}

FocusCandidate mapped_candidate(const SubjectProposal& proposal) {
    FocusCandidate candidate;
    candidate.target = proposal.source;
    candidate.target.roi = mapped_roi(proposal);
    candidate.score = proposal.region.score;
    return candidate;
}
}

HRESULT make_subject_region(const SubjectMaskInput& input, SubjectRegion& out, const CandidateCancelled& cancelled) {
    out = {};
    try {
        if (interrupted(cancelled)) return kCancelled;
        size_t count = 0;
        if (!dimensions(input.width, input.height, count) || !input.logits || input.count != count ||
            !std::isfinite(input.quality)) return E_INVALIDARG;
        std::vector<std::uint8_t> raw(count, 0);
        size_t area = 0, stable = 0, loose = 0, perimeter_area = 0;
        bool left = false, top = false, right = false, bottom = false;
        for (int y = 0; y < input.height; ++y) {
            if (interrupted(cancelled)) return kCancelled;
            for (int x = 0; x < input.width; ++x) {
                const size_t index = static_cast<size_t>(y) * input.width + x;
                const float value = input.logits[index];
                if (!std::isfinite(value)) return E_INVALIDARG;
                stable += value > 1.f;
                loose += value > -1.f;
                if (value <= 0.f) continue;
                raw[index] = 1; ++area;
                left = left || x == 0; right = right || x == input.width - 1;
                top = top || y == 0; bottom = bottom || y == input.height - 1;
                // The union of edge pixels counts each corner once.
                perimeter_area += x == 0 || x == input.width - 1 || y == 0 || y == input.height - 1;
            }
        }
        if (input.quality < .8f || !suitable_area(area, count)) return S_FALSE;
        const double stability = static_cast<double>(stable) / loose;
        if (stability < .9) return S_FALSE;
        const size_t perimeter = static_cast<size_t>(2 * input.width + 2 * input.height - 4);
        if (left && top && right && bottom && perimeter_area * 100 >= perimeter * 85) return S_FALSE;

        std::vector<int> queue, best;
        queue.reserve(count);
        RECT best_bounds{};
        for (int y = 0; y < input.height; ++y) {
            if (interrupted(cancelled)) return kCancelled;
            for (int x = 0; x < input.width; ++x) {
                const int first = y * input.width + x;
                if (!raw[first]) continue;
                queue.clear(); queue.push_back(first); raw[first] = 0;
                RECT bounds{x, y, x + 1, y + 1};
                for (size_t head = 0; head < queue.size(); ++head) {
                    if ((head & 255) == 0 && interrupted(cancelled)) return kCancelled;
                    const int index = queue[head], cx = index % input.width, cy = index / input.width;
                    bounds.left = (std::min)(bounds.left, static_cast<long>(cx));
                    bounds.top = (std::min)(bounds.top, static_cast<long>(cy));
                    bounds.right = (std::max)(bounds.right, static_cast<long>(cx + 1));
                    bounds.bottom = (std::max)(bounds.bottom, static_cast<long>(cy + 1));
                    for (int ny = (std::max)(0, cy - 1); ny <= (std::min)(input.height - 1, cy + 1); ++ny)
                        for (int nx = (std::max)(0, cx - 1); nx <= (std::min)(input.width - 1, cx + 1); ++nx) {
                            const int next = ny * input.width + nx;
                            if (raw[next]) { raw[next] = 0; queue.push_back(next); }
                        }
                }
                // Row-major traversal settles equal-area component ties.
                if (queue.size() > best.size()) { best = queue; best_bounds = bounds; }
            }
        }
        if (best.size() * 2 < area || !suitable_area(best.size(), count)) return S_FALSE;
        SubjectRegion region;
        region.width = input.width; region.height = input.height;
        region.mask.assign(count, 0); region.bounds = best_bounds;
        for (size_t i = 0; i < best.size(); ++i) {
            if ((i & 255) == 0 && interrupted(cancelled)) return kCancelled;
            region.mask[best[i]] = 1;
        }
        region.area_fraction = static_cast<double>(best.size()) / count;
        const double coherence = static_cast<double>(best.size()) / area;
        region.score = (std::clamp)(static_cast<double>(input.quality), 0., 1.) * stability *
            std::sqrt(region.area_fraction) * coherence;
        if (interrupted(cancelled)) return kCancelled;
        out = std::move(region);
        return S_OK;
    } catch (const std::bad_alloc&) { return E_OUTOFMEMORY; }
      catch (...) { return E_FAIL; }
}

HRESULT rank_subject_regions(const std::vector<SubjectProposal>& proposals, std::vector<FocusCandidate>& out,
                             const CandidateCancelled& cancelled, unsigned max_candidates) {
    out.clear();
    try {
        if (interrupted(cancelled)) return kCancelled;
        if (!max_candidates || max_candidates > 32 || proposals.size() > kMaxProposals) return E_INVALIDARG;
        struct Group { size_t first, count; };
        std::vector<Group> groups;
        std::vector<size_t> group_ids, order;
        groups.reserve(4); group_ids.reserve(proposals.size()); order.reserve(proposals.size());
        double largest_area = 0;
        for (size_t i = 0; i < proposals.size(); ++i) {
            if (interrupted(cancelled)) return kCancelled;
            const auto& proposal = proposals[i];
            if (!valid_source(proposal.source)) return E_INVALIDARG;
            const HRESULT hr = validate_region(proposal.region, cancelled);
            if (FAILED(hr)) return hr;
            size_t group = 0;
            for (; group < groups.size(); ++group) {
                const auto& first = proposals[groups[group].first];
                if (!same_source(first.source, proposal.source)) continue;
                if (!same_metadata(first.source, proposal.source) || first.region.width != proposal.region.width ||
                    first.region.height != proposal.region.height) return E_INVALIDARG;
                break;
            }
            if (group == groups.size()) {
                if (groups.size() == 4) return E_INVALIDARG;
                groups.push_back({i, 0});
            }
            if (++groups[group].count > 36) return E_INVALIDARG;
            group_ids.push_back(group);
            largest_area = (std::max)(largest_area, proposal.region.area_fraction);
            order.push_back(i);
        }
        std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) {
            const auto& x = proposals[a]; const auto& y = proposals[b];
            if (x.region.score != y.region.score) return x.region.score > y.region.score;
            if (x.source.slot != y.source.slot) return x.source.slot < y.source.slot;
            if (x.region.bounds.top != y.region.bounds.top) return x.region.bounds.top < y.region.bounds.top;
            return x.region.bounds.left < y.region.bounds.left;
        });
        std::vector<size_t> kept;
        kept.reserve(max_candidates);
        for (const size_t index : order) {
            if (interrupted(cancelled)) return kCancelled;
            const auto& proposal = proposals[index];
            // Normalized source area keeps differing slot resolutions comparable.
            if (proposal.region.area_fraction < largest_area * .1) continue;
            const auto roi = mapped_roi(proposal);
            if (roi.right - roi.left < 2 || roi.bottom - roi.top < 2) continue;
            bool duplicate = false;
            for (const size_t previous : kept) {
                if (group_ids[previous] != group_ids[index]) continue;
                const HRESULT hr = duplicate_mask(proposal.region, proposals[previous].region, cancelled, duplicate);
                if (FAILED(hr)) return hr;
                if (duplicate) break;
            }
            if (!duplicate) kept.push_back(index);
            if (kept.size() == max_candidates) break;
        }
        std::vector<FocusCandidate> result;
        result.reserve(kept.size());
        for (const size_t index : kept) {
            if (interrupted(cancelled)) return kCancelled;
            result.push_back(mapped_candidate(proposals[index]));
        }
        if (interrupted(cancelled)) return kCancelled;
        out = std::move(result);
        return S_OK;
    } catch (const std::bad_alloc&) { return E_OUTOFMEMORY; }
      catch (...) { return E_FAIL; }
}
}

