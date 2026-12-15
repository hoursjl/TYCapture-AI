#include "focus_candidate_worker.h"
#include <limits>
#include <new>
#include <system_error>
#include <utility>

namespace tycapture {
FocusCandidateWorker::FocusCandidateWorker(Analyse analyse)
    : analyse_(analyse ? std::move(analyse) : Analyse(find_focus_candidates)) {}

FocusCandidateWorker::~FocusCandidateWorker() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stopping_ = true;
        invalidate_locked();
    }
    wake_.notify_one();
    if (thread_.joinable()) thread_.join();
}

void FocusCandidateWorker::invalidate_locked() {
    // Reserve the final epoch for cancellation, preventing wraparound reuse.
    const auto epoch = epoch_.load();
    if (epoch != (std::numeric_limits<std::uint64_t>::max)()) epoch_.store(epoch + 1);
    if (active_) active_->cancellation.cancel();
    if (pending_ && pending_->job) pending_->job->cancellation.cancel();
    pending_.reset();
    result_ = {};
    completed_ = false;
}

HRESULT FocusCandidateWorker::submit(CandidateInput input) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (stopping_) return E_ABORT;
    // Reject shared controls before changing any owned task or progress state.
    if (input.job && (input.job == active_ || (pending_ && input.job == pending_->job))) return E_INVALIDARG;
    if (epoch_.load() >= (std::numeric_limits<std::uint64_t>::max)() - 1)
        return HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
    if (!thread_.joinable()) {
        try { thread_ = std::thread(&FocusCandidateWorker::run, this); }
        catch (const std::bad_alloc&) { return E_OUTOFMEMORY; }
        catch (const std::system_error&) { return E_FAIL; }
        catch (...) { return E_FAIL; }
    }
    if (!input.job) {
        try { input.job = std::make_shared<CandidateJobControl>(); }
        catch (const std::bad_alloc&) { return E_OUTOFMEMORY; }
    }
    input.job->total_regions.store(static_cast<unsigned>(input.regions.size()));
    input.job->completed_regions.store(0);
    invalidate_locked();
    pending_ = std::move(input);
    wake_.notify_one();
    return S_OK;
}

void FocusCandidateWorker::cancel() {
    std::lock_guard<std::mutex> lock(mutex_);
    invalidate_locked();
}

bool FocusCandidateWorker::poll(CandidateResult& output) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!completed_) return false;
    output = std::move(result_);
    result_ = {};
    completed_ = false;
    return true;
}

bool FocusCandidateWorker::busy() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return active_ || pending_.has_value();
}

bool FocusCandidateWorker::progress(CandidateProgress& output) const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (pending_ && pending_->job) {
        output = {pending_->generation, 0, pending_->job->total_regions.load()}; return true;
    }
    if (active_ && active_epoch_ == epoch_.load()) {
        output = {active_generation_, active_->completed_regions.load(), active_->total_regions.load()}; return true;
    }
    return false;
}

void FocusCandidateWorker::run() {
    for (;;) {
        CandidateInput input;
        std::uint64_t epoch = 0;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            wake_.wait(lock, [this] { return stopping_ || pending_.has_value(); });
            if (stopping_) return;
            input = std::move(*pending_);
            pending_.reset();
            epoch = epoch_.load();
            active_ = input.job;
            active_epoch_ = epoch; active_generation_ = input.generation;
        }
        CandidateResult result;
        try {
            result = analyse_(input, [this, epoch] { return epoch_.load() != epoch; });
        } catch (const std::bad_alloc&) { result.hr = E_OUTOFMEMORY; }
          catch (...) { result.hr = E_FAIL; }
        // Completion identity belongs to the submitted input, including failures.
        result.generation = input.generation;
        if (FAILED(result.hr)) result.candidates.clear();
        {
            std::lock_guard<std::mutex> lock(mutex_);
            active_.reset();
            if (!stopping_ && epoch_.load() == epoch) {
                result_ = std::move(result);
                completed_ = true;
            }
        }
    }
}
}
