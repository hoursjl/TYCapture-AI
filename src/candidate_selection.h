#pragma once
#include "focus_candidates.h"

namespace tycapture {
// Candidate state is owned exclusively by the UI thread.
class CandidateSelection {
public:
    HRESULT begin(std::shared_ptr<const VideoFrame> frame, std::vector<FocusTargetSnapshot> regions);
    void cancel();
    bool active() const;
    bool pending() const;
    const CandidateInput& input() const;
    const CandidateResult& result() const;
    bool accept(CandidateResult result);
    bool matches(bool split, std::uint64_t session, std::uint64_t geometry) const;
    int hit_test(POINT point, const RECT& display) const;
    bool choose(size_t index, FocusTargetSnapshot& target) const;
private:
    CandidateInput input_;
    CandidateResult result_;
    std::uint64_t generation_ = 0;
    bool active_ = false, pending_ = false;
};
}
