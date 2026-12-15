#pragma once
#include "tracking_inference.h"
#include <atomic>
#include <functional>
#include <memory>

namespace tycapture {
inline constexpr UINT kTrackingFrameReadyMessage=WM_APP+7;
// Backend calls are serialized on one persistent worker, including accept.
class TrackingBackend {
public:
    virtual ~TrackingBackend() = default;
    virtual HRESULT prepare(CandidateCancellation&) = 0;
    virtual HRESULT initialize(const VideoFrame&, const TrackingBinding&, TrackingObservation&, CandidateCancellation&) = 0;
    virtual HRESULT evaluate(const VideoFrame&, TrackingObservation&, CandidateCancellation&) = 0;
    virtual HRESULT accept(const TrackingObservation&) = 0;
};
using TrackingBackendFactory = std::function<std::unique_ptr<TrackingBackend>()>;
// An optional owned clock supports deterministic replay without callbacks into UI state.
using TrackingClock = std::shared_ptr<std::atomic<std::uint64_t>>;
enum class TrackingWorkKind { Prepared, Initialized, Evaluated, Failed };
struct TrackingWorkEvent {
    TrackingWorkKind kind = TrackingWorkKind::Failed;
    std::uint64_t generation = 0;
    HRESULT status = E_PENDING;
    std::shared_ptr<const TrackingAnalyzedResult> analyzed;
};
struct TrackingWorkerStats {
    bool busy = false, awaiting_ack = false, finished = false;
    unsigned pending_frames = 0, running_frames = 0, result_frames = 0;
};
class TrackingWorker {
public:
    explicit TrackingWorker(TrackingBackendFactory factory = {}, TrackingClock clock = {});
    ~TrackingWorker();
    TrackingWorker(const TrackingWorker&) = delete;
    TrackingWorker& operator=(const TrackingWorker&) = delete;
    HRESULT prepare(std::uint64_t generation);
    HRESULT initialize(std::uint64_t generation, std::shared_ptr<const VideoFrame>, const TrackingBinding&);
    HRESULT submit(std::uint64_t generation, std::shared_ptr<const VideoFrame>, const VideoFrameSource&);
    bool poll(TrackingWorkEvent&);
    HRESULT acknowledge(std::uint64_t generation, std::uint64_t source_sequence, bool accepted);
    void cancel();
    void request_close();
    bool finished() const;
    // Diagnostic/non-UI reclamation only; never wait for native model calls on UI.
    bool join_for(unsigned timeout_ms);
    TrackingWorkerStats stats() const;
    // Notifications contain no owner pointer and never call UI methods off-thread.
    void set_completion_window(HWND window,UINT message);
private:
    struct State;
    std::shared_ptr<State> state_;
    struct Thread;
    std::unique_ptr<Thread> thread_;
};
}
