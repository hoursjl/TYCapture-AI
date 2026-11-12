#pragma once
#include <windows.h>
#include <atomic>
#include <functional>
#include <mutex>

namespace tycapture {
class CandidateCancellation {
public:
    void cancel(HRESULT reason = HRESULT_FROM_WIN32(ERROR_CANCELLED));
    HRESULT status() const { return status_.load(); }
    void register_run(std::function<void()> terminate);
    void unregister_run();
private:
    std::atomic<HRESULT> status_{S_OK};
    std::mutex mutex_;
    std::function<void()> terminate_;
};
struct CandidateJobControl {
    CandidateCancellation cancellation;
    std::atomic<unsigned> completed_regions{0}, total_regions{0};
};
}
