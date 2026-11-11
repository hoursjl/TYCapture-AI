#pragma once
#include "focus_target.h"
#include "preview.h"
#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

namespace tycapture {
struct FocusCandidate { FocusTargetSnapshot target; double score = 0; };
struct CandidateInput {
    std::shared_ptr<const VideoFrame> frame;
    std::vector<FocusTargetSnapshot> regions;
    std::uint64_t generation = 0;
};
struct CandidateResult {
    HRESULT hr = E_PENDING;
    std::uint64_t generation = 0, elapsed_us = 0;
    std::vector<FocusCandidate> candidates;
};
using CandidateCancelled = std::function<bool()>;
CandidateResult find_focus_candidates(const CandidateInput&, const CandidateCancelled& cancelled = {});
}
