#pragma once
#include "preview.h"
#include "candidate_cancel.h"
#include <memory>
namespace tycapture {
// Boxes use half-open coordinates in the original frame's selected source rectangle.
struct Detection {
 RECT roi{}; int class_id = -1; float score = 0;
 // Nonzero only for a fresh, quality-approved native visual template observation.
 // This is continuity evidence, never a physical identity or a predicted box.
 std::uint64_t visual_tracking_id = 0;
};
struct DetectionBatch { VideoFrameSource source; std::vector<Detection> objects; };
// A single background worker owns the detector; only cancellation is cross-thread.
class ObjectDetector {
public:
 ObjectDetector(); ~ObjectDetector();
 ObjectDetector(const ObjectDetector&) = delete;
 ObjectDetector& operator=(const ObjectDetector&) = delete;
 HRESULT prepare(CandidateCancellation&);
 HRESULT detect(const VideoFrame&, const VideoFrameSource&, DetectionBatch&, CandidateCancellation&);
 static const char* class_name_utf8(int);
 static const wchar_t* class_name_wide(int);
private: struct Impl; std::unique_ptr<Impl> impl_;
};
namespace detection_detail {
// Pinned NanoDet-Plus-m_416: float [1,3598,112], 80 quality scores + 4x8 DFL bins.
// Strides are 8/16/32/64 with ceil grids. No objectness multiplication or sigmoid.
// Classwise NMS retains at most 128 candidates per class and 128 final objects.
HRESULT postprocess(const float*, size_t, const std::vector<int64_t>&, const RECT&,
                    float score_threshold, float nms_threshold, std::vector<Detection>&);
// The pinned keep_ratio=false pipeline uses origin-aligned 416x416 warp, zero
// borders, BGR mean/std normalization and independent x/y inverse coordinates.
HRESULT preprocess(const VideoFrame&, const VideoFrameSource&, std::vector<float>&, CandidateCancellation&);
}
}
