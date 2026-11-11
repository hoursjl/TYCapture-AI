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
    HRESULT submit(CandidateInput input);
    void cancel();
    bool poll(CandidateResult& output);
private:
    void run();
    void invalidate_locked();
    Analyse analyse_;
    std::mutex mutex_;
    std::condition_variable wake_;
    std::thread thread_;
    std::atomic<std::uint64_t> epoch_{0};
    std::optional<CandidateInput> pending_;
    CandidateResult result_;
    bool stopping_ = false, completed_ = false;
};
}
