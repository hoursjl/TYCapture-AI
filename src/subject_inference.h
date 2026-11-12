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
CandidateResult infer_subject_candidates(const CandidateInput&, const CandidateCancelled&);
}

