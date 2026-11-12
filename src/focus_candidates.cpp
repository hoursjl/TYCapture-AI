#include "focus_candidates.h"
#include "subject_inference.h"
#include <chrono>
#include <new>
namespace tycapture {
CandidateResult find_focus_candidates(const CandidateInput& input, const CandidateCancelled& cancelled) {
    const auto start = std::chrono::steady_clock::now();
    CandidateResult result; result.generation = input.generation;
    try {
        if (cancelled && cancelled()) result.hr = HRESULT_FROM_WIN32(ERROR_CANCELLED);
        else if (!valid_subject_candidate_input(input)) result.hr = E_INVALIDARG;
        else result = infer_subject_candidates(input, cancelled);
    } catch (const std::bad_alloc&) { result.hr = E_OUTOFMEMORY; }
      catch (...) { result.hr = E_FAIL; }
    if (FAILED(result.hr)) result.candidates.clear();
    result.elapsed_us = static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-start).count());
    return result;
}
}
