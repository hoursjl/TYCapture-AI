#pragma once
#include "focus_candidates.h"
#include <array>
namespace tycapture {
struct SubjectPixels {
    int width = 0, height = 0, analysis_width = 0, analysis_height = 0;
    std::vector<float> rgb;
};
bool valid_subject_candidate_input(const CandidateInput&);
HRESULT prepare_subject_pixels(const VideoFrame&, const FocusTargetSnapshot&, SubjectPixels&, const CandidateCancelled& = {});
std::array<float, 4> subject_grid_point(const SubjectPixels&, unsigned);
// A bounded auxiliary owner retains exactly one encoder and decoder session pair.
class SubjectInference {
public:
    explicit SubjectInference(bool auxiliary_runtime = false);
    ~SubjectInference();
    CandidateResult infer(const CandidateInput&, const CandidateCancelled& = {}, unsigned max_candidates = 3);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
CandidateResult infer_subject_candidates(const CandidateInput&, const CandidateCancelled&);
}

