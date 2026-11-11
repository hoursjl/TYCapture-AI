#include "focus_candidates.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <new>
#include <utility>

namespace tycapture {
namespace {
constexpr int kAnalysisSide = 256;
constexpr std::uint64_t kFrameBytes = 256ULL * 1024 * 1024;
constexpr HRESULT kCancelled = HRESULT_FROM_WIN32(ERROR_CANCELLED);

bool interrupted(const CandidateCancelled& cancelled) { return cancelled && cancelled(); }

bool valid_input(const CandidateInput& input) {
    if (!input.frame || input.regions.empty() || input.regions.size() > 4) return false;
    const auto& frame = *input.frame;
    if (frame.width <= 0 || frame.height <= 0 || frame.width > 16384 || frame.height > 16384 ||
        frame.stride <= 0 || static_cast<std::uint64_t>(frame.width) * 3 > static_cast<std::uint64_t>(frame.stride)) return false;
    const auto bytes = static_cast<std::uint64_t>(frame.stride) * frame.height;
    if (bytes > kFrameBytes || bytes > frame.pixels.size()) return false;
    for (const auto& region : input.regions) {
        const auto& r = region.roi;
        if (region.frame_width != frame.width || region.frame_height != frame.height ||
            r.left < 0 || r.top < 0 || r.right > frame.width || r.bottom > frame.height ||
            r.right <= r.left || r.bottom <= r.top) return false;
    }
    return true;
}

struct Integral {
    int pitch;
    std::vector<int> values;
    Integral(int width, int height) : pitch(width + 1), values(static_cast<size_t>(pitch) * (height + 1), 0) {}
    double mean(int x, int y, int radius, int width, int height) const {
        const int left = (std::max)(0, x - radius), right = (std::min)(width, x + radius + 1);
        const int top = (std::max)(0, y - radius), bottom = (std::min)(height, y + radius + 1);
        const int sum = values[static_cast<size_t>(bottom) * pitch + right] - values[static_cast<size_t>(bottom) * pitch + left]
                      - values[static_cast<size_t>(top) * pitch + right] + values[static_cast<size_t>(top) * pitch + left];
        return static_cast<double>(sum) / ((right - left) * (bottom - top));
    }
};

double median(std::vector<double>& values) {
    const auto middle = values.begin() + values.size() / 2;
    std::nth_element(values.begin(), middle, values.end());
    if (values.size() & 1) return *middle;
    return (*middle + *std::max_element(values.begin(), middle)) / 2;
}

HRESULT analyse_region(const VideoFrame& frame, const FocusTargetSnapshot& source,
                       const CandidateCancelled& cancelled, std::vector<FocusCandidate>& candidates) {
    const long source_width = source.roi.right - source.roi.left;
    const long source_height = source.roi.bottom - source.roi.top;
    const long longest = (std::max)(source_width, source_height);
    const int width = longest <= kAnalysisSide ? static_cast<int>(source_width) :
        (std::max)(1, static_cast<int>(static_cast<std::int64_t>(source_width) * kAnalysisSide / longest));
    const int height = longest <= kAnalysisSide ? static_cast<int>(source_height) :
        (std::max)(1, static_cast<int>(static_cast<std::int64_t>(source_height) * kAnalysisSide / longest));
    const int pixels = width * height;
    std::array<Integral, 3> integral{Integral(width, height), Integral(width, height), Integral(width, height)};
    // RGB24 capture storage is BGR; sample centers remain inside the source ROI.
    for (int y = 0; y < height; ++y) {
        if (interrupted(cancelled)) return kCancelled;
        const long sy = source.roi.top + static_cast<long>((static_cast<std::int64_t>(2 * y + 1) * source_height) / (2 * height));
        const long row = frame.bottom_up ? frame.height - 1 - sy : sy;
        std::array<int, 3> sums{};
        for (int x = 0; x < width; ++x) {
            const long sx = source.roi.left + static_cast<long>((static_cast<std::int64_t>(2 * x + 1) * source_width) / (2 * width));
            const auto* bgr = frame.pixels.data() + static_cast<size_t>(row) * frame.stride + static_cast<size_t>(sx) * 3;
            const int b = bgr[0], g = bgr[1], r = bgr[2];
            const std::array<int, 3> channels{(77 * r + 150 * g + 29 * b + 128) / 256, r - g, b - g};
            for (size_t c = 0; c < integral.size(); ++c) {
                sums[c] += channels[c];
                integral[c].values[static_cast<size_t>(y + 1) * integral[c].pitch + x + 1] =
                    integral[c].values[static_cast<size_t>(y) * integral[c].pitch + x + 1] + sums[c];
            }
        }
    }
    std::vector<double> scores(static_cast<size_t>(pixels));
    for (int y = 0; y < height; ++y) {
        if (interrupted(cancelled)) return kCancelled;
        for (int x = 0; x < width; ++x) {
            const auto mean = [&](int channel, int radius) { return integral[channel].mean(x, y, radius, width, height); };
            scores[static_cast<size_t>(y) * width + x] = std::abs(mean(0, 2) - mean(0, 8)) + std::abs(mean(0, 2) - mean(0, 24)) +
                (std::abs(mean(1, 2) - mean(1, 24)) + std::abs(mean(2, 2) - mean(2, 24))) / 2;
        }
    }
    if (interrupted(cancelled)) return kCancelled;
    auto ordered = scores;
    const double center = median(ordered);
    for (auto& score : ordered) score = std::abs(score - center);
    const double threshold = (std::max)(18.0, center + 3 * median(ordered));
    std::vector<unsigned char> mask(static_cast<size_t>(pixels)), dilated(mask.size()), closed(mask.size());
    for (int y = 0; y < height; ++y) {
        if (interrupted(cancelled)) return kCancelled;
        for (int x = 0; x < width; ++x) mask[static_cast<size_t>(y) * width + x] = scores[static_cast<size_t>(y) * width + x] >= threshold;
    }
    // Replicated borders preserve response components touching an image edge.
    for (int stage = 0; stage < 2; ++stage) {
        const auto& from = stage == 0 ? mask : dilated;
        auto& to = stage == 0 ? dilated : closed;
        for (int y = 0; y < height; ++y) {
            if (interrupted(cancelled)) return kCancelled;
            for (int x = 0; x < width; ++x) {
                unsigned char value = stage == 0 ? 0 : 1;
                for (int dy = -1; dy <= 1; ++dy) for (int dx = -1; dx <= 1; ++dx) {
                    const auto sample = from[static_cast<size_t>((std::clamp)(y + dy, 0, height - 1)) * width + (std::clamp)(x + dx, 0, width - 1)];
                    value = stage == 0 ? static_cast<unsigned char>(value | sample) : static_cast<unsigned char>(value & sample);
                }
                to[static_cast<size_t>(y) * width + x] = value;
            }
        }
    }
    std::vector<int> queue;
    queue.reserve(static_cast<size_t>(pixels));
    const double minimum = (std::max)(6.0, pixels * .002);
    for (int y = 0; y < height; ++y) {
        if (interrupted(cancelled)) return kCancelled;
        for (int x = 0; x < width; ++x) {
            const int first = y * width + x;
            if (!closed[first]) continue;
            closed[first] = 0;
            queue.clear(); queue.push_back(first);
            int left = x, right = x + 1, top = y, bottom = y + 1;
            double sum = 0;
            for (size_t head = 0; head < queue.size(); ++head) {
                if ((head & 255) == 0 && interrupted(cancelled)) return kCancelled;
                const int index = queue[head], cx = index % width, cy = index / width;
                sum += scores[index];
                left = (std::min)(left, cx); right = (std::max)(right, cx + 1);
                top = (std::min)(top, cy); bottom = (std::max)(bottom, cy + 1);
                for (int ny = (std::max)(0, cy - 1); ny <= (std::min)(height - 1, cy + 1); ++ny)
                    for (int nx = (std::max)(0, cx - 1); nx <= (std::min)(width - 1, cx + 1); ++nx) {
                        const int next = ny * width + nx;
                        if (closed[next]) { closed[next] = 0; queue.push_back(next); }
                    }
            }
            if (queue.size() < minimum || right - left < 3 || bottom - top < 3 ||
                (right - left) * (bottom - top) > pixels * .8) continue;
            const int padx = (std::max)(2, (right - left + 9) / 10), pady = (std::max)(2, (bottom - top + 9) / 10);
            left = (std::max)(0, left - padx); right = (std::min)(width, right + padx);
            top = (std::max)(0, top - pady); bottom = (std::min)(height, bottom + pady);
            FocusCandidate candidate;
            candidate.target = source;
            // Floor leading edges and ceil trailing edges to retain the full box.
            candidate.target.roi = {
                source.roi.left + static_cast<long>(static_cast<std::int64_t>(left) * source_width / width),
                source.roi.top + static_cast<long>(static_cast<std::int64_t>(top) * source_height / height),
                source.roi.left + static_cast<long>((static_cast<std::int64_t>(right) * source_width + width - 1) / width),
                source.roi.top + static_cast<long>((static_cast<std::int64_t>(bottom) * source_height + height - 1) / height)};
            candidate.score = sum / queue.size() * std::sqrt(static_cast<double>(queue.size()) / pixels);
            candidates.push_back(std::move(candidate));
        }
    }
    return S_OK;
}

double intersection_over_union(const RECT& a, const RECT& b) {
    const auto width = (std::max)(0L, (std::min)(a.right, b.right) - (std::max)(a.left, b.left));
    const auto height = (std::max)(0L, (std::min)(a.bottom, b.bottom) - (std::max)(a.top, b.top));
    const auto overlap = static_cast<std::int64_t>(width) * height;
    const auto area = static_cast<std::int64_t>(a.right - a.left) * (a.bottom - a.top) +
                      static_cast<std::int64_t>(b.right - b.left) * (b.bottom - b.top);
    return static_cast<double>(overlap) / (area - overlap);
}
}

CandidateResult find_focus_candidates(const CandidateInput& input, const CandidateCancelled& cancelled) {
    const auto started = std::chrono::steady_clock::now();
    CandidateResult result;
    result.generation = input.generation;
    try {
        if (interrupted(cancelled)) result.hr = kCancelled;
        else if (!valid_input(input)) result.hr = E_INVALIDARG;
        else {
            std::vector<FocusCandidate> proposals;
            result.hr = S_OK;
            for (const auto& region : input.regions) {
                if (interrupted(cancelled)) { result.hr = kCancelled; break; }
                result.hr = analyse_region(*input.frame, region, cancelled, proposals);
                if (FAILED(result.hr)) break;
            }
            if (SUCCEEDED(result.hr)) {
                std::stable_sort(proposals.begin(), proposals.end(), [](const auto& a, const auto& b) {
                    if (a.score != b.score) return a.score > b.score;
                    if (a.target.slot != b.target.slot) return a.target.slot < b.target.slot;
                    if (a.target.roi.top != b.target.roi.top) return a.target.roi.top < b.target.roi.top;
                    return a.target.roi.left < b.target.roi.left;
                });
                for (auto& proposal : proposals) {
                    if (interrupted(cancelled)) { result.hr = kCancelled; break; }
                    const bool duplicate = std::any_of(result.candidates.begin(), result.candidates.end(), [&](const auto& kept) {
                        return kept.target.slot == proposal.target.slot && intersection_over_union(kept.target.roi, proposal.target.roi) > .5;
                    });
                    if (!duplicate) result.candidates.push_back(std::move(proposal));
                    if (result.candidates.size() == 3) break;
                }
                if (interrupted(cancelled)) result.hr = kCancelled;
            }
        }
    } catch (const std::bad_alloc&) { result.hr = E_OUTOFMEMORY; }
      catch (...) { result.hr = E_FAIL; }
    if (FAILED(result.hr)) result.candidates.clear();
    result.elapsed_us = static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now() - started).count());
    return result;
}
}
