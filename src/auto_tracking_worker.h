#pragma once
#include "object_detection.h"
#include <atomic>
#include <functional>
namespace tycapture {
inline constexpr UINT kAutoTrackingReadyMessage = WM_APP + 8;
struct AutoTrackingAuxStats {bool busy = false;unsigned completed = 0;std::uint64_t last_elapsed_ms = 0;};
// Calls, including acceptance, are serialized on the persistent primary worker.
class AutoTrackingBackend {
public:
    virtual ~AutoTrackingBackend() = default;
    virtual HRESULT analyze(const VideoFrame&, std::vector<DetectionBatch>&, CandidateCancellation&) = 0;
    virtual void acknowledge(bool accepted) noexcept = 0;
    virtual void cancel() noexcept {}
    virtual AutoTrackingAuxStats auxiliary_stats() const noexcept { return {}; }
};
using AutoTrackingBackendFactory = std::function<std::unique_ptr<AutoTrackingBackend>()>;
using AutoTrackingClock = std::shared_ptr<std::atomic<std::uint64_t>>;
struct AutoTrackingWork {
    std::uint64_t generation = 0, completed_tick = 0;
    HRESULT status = E_PENDING;
    std::shared_ptr<const VideoFrame> frame;
    std::vector<DetectionBatch> batches;
};
struct AutoTrackingWorkerStats {
    bool busy = false, awaiting_ack = false, finished = false;
    unsigned pending_frames = 0, running_frames = 0, result_frames = 0;
    AutoTrackingAuxStats auxiliary;
};
// Global selection uses normalized visible area and visual quality before admission.
void select_auto_candidates(std::vector<DetectionBatch>&, const std::vector<DetectionBatch>& incumbents = {});
class AutoTrackingWorker {
public:
    explicit AutoTrackingWorker(AutoTrackingBackendFactory = {}, AutoTrackingClock = {});
    ~AutoTrackingWorker();
    HRESULT submit(std::uint64_t generation, std::shared_ptr<const VideoFrame>);
    bool poll(AutoTrackingWork&);
    HRESULT acknowledge(std::uint64_t generation, std::uint64_t frame_sequence, bool accepted);
    void cancel();
    void request_close();
    bool finished() const;
    bool join_for(unsigned timeout_ms);
    AutoTrackingWorkerStats stats() const;
    void set_completion_window(HWND, UINT);
private:
    struct State; struct Thread;
    std::shared_ptr<State> state_;
    std::unique_ptr<Thread> thread_;
};
}
