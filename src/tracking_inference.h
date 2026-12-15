#pragma once
#include "tracking_types.h"
#include "candidate_cancel.h"
#include <array>
#include <memory>
#include <vector>

namespace tycapture {
// One worker owns this backend; cancellation alone may be called from another thread.
class TrackingInference {
public:
    TrackingInference();
    // Auxiliary discovery must not compete with the primary detector's pool.
    explicit TrackingInference(bool auxiliary);
    ~TrackingInference();
    TrackingInference(const TrackingInference&) = delete;
    TrackingInference& operator=(const TrackingInference&) = delete;
    // Prepare on a background worker before capturing the fresh initialization frame.
    HRESULT prepare(CandidateCancellation&);
    // Share immutable model sessions; each clone owns only its template and motion.
    std::unique_ptr<TrackingInference> share_sessions() const;
    // Initial ROI still needs UI approval; it is not a pending backend accept.
    HRESULT initialize(const VideoFrame&, const TrackingBinding&, TrackingObservation&,
                       CandidateCancellation&);
    // S_OK reports a computed observation, not quality approval or publication.
    HRESULT evaluate(const VideoFrame&, TrackingObservation&, CandidateCancellation&);
    // Accept only the exact pending evaluated candidate after controller UI S_OK.
    HRESULT accept(const TrackingObservation&);
private:
    bool auxiliary_ = false;
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

namespace tracking_detail {
struct Motion { double cx = 0, cy = 0, width = 0, height = 0; };
HRESULT crop_tensor(const VideoFrame&, const RECT& source, double cx, double cy,
                    int original_size, int model_size, const std::array<unsigned char, 3>& average,
                    std::vector<float>&, CandidateCancellation&);
HRESULT decode(const float* scores, size_t score_count, const float* boxes, size_t box_count,
               const Motion&, const RECT& source, Motion&, double& score);
}
}
