#pragma once
#include "focus_candidates.h"
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <optional>
#include <thread>

namespace tycapture {
class FocusCandidateWorker {
public:
    using Analyse = std::function<CandidateResult(const CandidateInput&, const CandidateCancelled&)>;
    explicit FocusCandidateWorker(Analyse analyse = {});
    ~FocusCandidateWorker();
    FocusCandidateWorker(const FocusCandidateWorker&) = delete;
    FocusCandidateWorker& operator=(const FocusCandidateWorker&) = delete;
    // Each non-null control must be independent of active/pending tasks; aliases are rejected.
    // A null control creates a fresh task, including same-generation replacement.
    HRESULT submit(CandidateInput input);
    void cancel();
    bool poll(CandidateResult& output);
    bool progress(CandidateProgress& output) const;
    // Canceled native work remains exclusive until its physical execution ends.
    bool busy() const;
private:
    void run();
    void invalidate_locked();
    Analyse analyse_;
    mutable std::mutex mutex_;
    std::condition_variable wake_;
    std::thread thread_;
    std::atomic<std::uint64_t> epoch_{0};
    std::optional<CandidateInput> pending_;
    CandidateResult result_;
    std::shared_ptr<CandidateJobControl> active_;
    std::uint64_t active_epoch_ = 0, active_generation_ = 0;
    bool stopping_ = false, completed_ = false;
};
}
