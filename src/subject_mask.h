#pragma once
#include "focus_candidates.h"

namespace tycapture {
struct SubjectMaskInput {
    int width = 0, height = 0;
    const float* logits = nullptr;
    size_t count = 0;
    float quality = 0;
};
struct SubjectRegion {
    int width = 0, height = 0;
    std::vector<std::uint8_t> mask; // One byte per pixel, values 0 or 1.
    RECT bounds{}; // Tight local half-open bounds, no margin.
    double score = 0, area_fraction = 0;
};
struct SubjectProposal { FocusTargetSnapshot source; SubjectRegion region; };
HRESULT make_subject_region(const SubjectMaskInput&, SubjectRegion&, const CandidateCancelled& = {});
HRESULT rank_subject_regions(const std::vector<SubjectProposal>&, std::vector<FocusCandidate>&, const CandidateCancelled& = {}, unsigned max_candidates = 3);
}
