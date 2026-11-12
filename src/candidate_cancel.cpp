#include "candidate_cancel.h"
namespace tycapture {
void CandidateCancellation::cancel(HRESULT reason) {
    HRESULT expected = S_OK;
    if (!status_.compare_exchange_strong(expected, reason)) return;
    // Registration owns callback lifetime; only this short callback holds the lock.
    std::lock_guard<std::mutex> lock(mutex_);
    if (terminate_) terminate_();
}
void CandidateCancellation::register_run(std::function<void()> terminate) {
    std::lock_guard<std::mutex> lock(mutex_);
    terminate_ = std::move(terminate);
    if (FAILED(status_.load()) && terminate_) terminate_();
}
void CandidateCancellation::unregister_run() {
    std::lock_guard<std::mutex> lock(mutex_);
    terminate_ = {};
}
}
