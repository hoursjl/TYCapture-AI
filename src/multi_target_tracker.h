#pragma once
#include "auto_tracking_types.h"
#include "object_detection.h"
#include <memory>
namespace tycapture {
// Single-owner value state. The caller serializes access to each instance.
// Stage update, snapshot and frame allocation on a copy, then commit with swap.
class MultiTargetTracker {
public:
    MultiTargetTracker();
    ~MultiTargetTracker();
    MultiTargetTracker(const MultiTargetTracker&);
    MultiTargetTracker& operator=(const MultiTargetTracker&);
    MultiTargetTracker(MultiTargetTracker&&) noexcept;
    MultiTargetTracker& operator=(MultiTargetTracker&&) noexcept;
    void swap(MultiTargetTracker&) noexcept;
    // A nonzero token identifies an explicit activation; enabled start is a no-op.
    HRESULT start(std::uint64_t mode_generation);
    void stop() noexcept;
    // Internal source/work invalidation preserves activation and ordinal allocation.
    void invalidate_sources() noexcept;
    // Source coordinates are frame-absolute. Failed updates preserve all live state.
    HRESULT update(const VideoFrame&, const std::vector<DetectionBatch>&, std::uint64_t now);
    // Selected input has at most eight detections; correspondence also governs retention.
    HRESULT update_selected(const VideoFrame&, const std::vector<DetectionBatch>&, std::uint64_t now);
    void expire(std::uint64_t now) noexcept;
    // Freshness is 300 ms inclusive; Searching rectangles are historical, never crops.
    // The value overload may throw; the HRESULT overload preserves output on OOM.
    std::vector<AutoTrackSnapshot> snapshot(std::uint64_t now) const;
    HRESULT snapshot(std::uint64_t now, std::vector<AutoTrackSnapshot>& output) const;
    bool enabled() const noexcept;
private:
    HRESULT update_impl(const VideoFrame&, const std::vector<DetectionBatch>&, std::uint64_t now, bool selected);
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}

