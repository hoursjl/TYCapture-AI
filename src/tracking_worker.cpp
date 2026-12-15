#include "tracking_worker.h"
#include <condition_variable>
#include <limits>
#include <mutex>
#include <new>
#include <optional>
#include <thread>
#include <utility>

namespace tycapture {
namespace {
constexpr auto kCanceled = HRESULT_FROM_WIN32(ERROR_CANCELLED);
constexpr auto kMismatch = HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);
class NativeBackend final : public TrackingBackend {
    TrackingInference backend_;
public:
    HRESULT prepare(CandidateCancellation& c) override { return backend_.prepare(c); }
    HRESULT initialize(const VideoFrame& f, const TrackingBinding& b, TrackingObservation& o, CandidateCancellation& c) override { return backend_.initialize(f,b,o,c); }
    HRESULT evaluate(const VideoFrame& f, TrackingObservation& o, CandidateCancellation& c) override { return backend_.evaluate(f,o,c); }
    HRESULT accept(const TrackingObservation& o) override { return backend_.accept(o); }
};
}
struct TrackingWorker::Thread { std::thread value; };
struct TrackingWorker::State {
    enum class Kind { Prepare, Initialize, Evaluate };
    struct Job {
        Kind kind = Kind::Prepare;
        std::uint64_t generation = 0;
        std::shared_ptr<const VideoFrame> frame;
        TrackingBinding binding;
        VideoFrameSource source;
        std::shared_ptr<CandidateCancellation> cancel;
    };
    struct Ack { std::uint64_t generation = 0, sequence = 0; bool accepted = false; };
    mutable std::mutex mutex;
    std::condition_variable changed;
    TrackingBackendFactory factory;
    TrackingClock clock;
    std::optional<Job> pending;
    std::optional<TrackingWorkEvent> event;
    std::optional<Ack> ack;
    std::shared_ptr<CandidateCancellation> cancellation;
    std::uint64_t generation = 0, last_generation = 0, awaiting_sequence = 0;
    TrackingBinding binding;
    bool closing = false, done = false, busy = false, awaiting = false;
    unsigned running_frames = 0, result_frames = 0;
    HWND completion_window=nullptr;
    UINT completion_message=0;

    static void run(std::shared_ptr<State> s) noexcept {
        std::unique_ptr<TrackingBackend> backend;
        for (;;) {
            Job job;
            {
                std::unique_lock<std::mutex> lock(s->mutex);
                s->changed.wait(lock,[&]{return s->closing || s->pending.has_value();});
                if (s->closing) break;
                job = std::move(*s->pending); s->pending.reset();
                s->busy = true; s->running_frames = job.frame ? 1 : 0;
            }
            TrackingWorkEvent output;
            output.generation = job.generation;
            output.kind = job.kind == Kind::Prepare ? TrackingWorkKind::Prepared :
                          job.kind == Kind::Initialize ? TrackingWorkKind::Initialized : TrackingWorkKind::Evaluated;
            try {
                HRESULT hr = job.cancel->status();
                if (SUCCEEDED(hr) && !backend) backend = s->factory();
                if (SUCCEEDED(hr) && !backend) hr = E_OUTOFMEMORY;
                TrackingObservation observation;
                if (SUCCEEDED(hr)) {
                    if (job.kind == Kind::Prepare) hr = backend->prepare(*job.cancel);
                    else if (job.kind == Kind::Initialize) hr = backend->initialize(*job.frame,job.binding,observation,*job.cancel);
                    else hr = backend->evaluate(*job.frame,observation,*job.cancel);
                }
                if (FAILED(job.cancel->status())) hr = job.cancel->status();
                output.status = hr;
                if (hr == S_OK && job.frame) {
                    auto analyzed = std::make_shared<TrackingAnalyzedResult>();
                    analyzed->frame = std::move(job.frame); analyzed->binding = std::move(job.binding);
                    analyzed->source = std::move(job.source); analyzed->observation = std::move(observation);
                    analyzed->generation = job.generation;
                    analyzed->completed_tick = s->clock ? s->clock->load() : GetTickCount64();
                    output.analyzed = std::move(analyzed);
                } else if (hr != S_OK) output.kind = TrackingWorkKind::Failed;
            } catch (const std::bad_alloc&) { output.status = E_OUTOFMEMORY; output.kind = TrackingWorkKind::Failed; }
              catch (...) { output.status = E_FAIL; output.kind = TrackingWorkKind::Failed; }
            job.frame.reset();
            bool approved = false, current = false;
            {
                std::unique_lock<std::mutex> lock(s->mutex);
                s->running_frames = 0; s->result_frames = output.analyzed ? 1U : 0U;
                current = !s->closing && s->generation == job.generation;
                if (current) {
                    s->event = output;
                    if (output.analyzed) {
                        s->awaiting = true; s->awaiting_sequence = output.analyzed->source.sequence;
                    }
                    const auto window=s->completion_window;
                    const auto message=s->completion_message;
                    lock.unlock();
                    if (window && message) PostMessageW(window,message,0,0);
                    lock.lock();
                    if (output.analyzed) {
                        s->changed.wait(lock,[&]{return s->closing || s->generation != job.generation || s->ack.has_value();});
                        current = !s->closing && s->generation == job.generation;
                        approved = current && s->ack && s->ack->accepted;
                        s->ack.reset(); s->awaiting = false; s->awaiting_sequence = 0;
                    }
                }
            }
            // Native accept and cancellation callbacks never execute under our mutex.
            HRESULT accepted = S_OK;
            if (approved && output.kind == TrackingWorkKind::Evaluated) {
                try { accepted = backend->accept(output.analyzed->observation); }
                catch (const std::bad_alloc&) { accepted = E_OUTOFMEMORY; }
                catch (...) { accepted = E_FAIL; }
            }
            output.analyzed.reset();
            HWND failure_window=nullptr;
            UINT failure_message=0;
            {
                std::lock_guard<std::mutex> lock(s->mutex);
                s->result_frames = 0;
                if (s->generation == job.generation && !s->closing) {
                    if (FAILED(accepted)) {
                        s->event = TrackingWorkEvent{TrackingWorkKind::Failed,job.generation,accepted,{}};
                        s->pending.reset();
                        failure_window=s->completion_window;failure_message=s->completion_message;
                    } else if (output.kind == TrackingWorkKind::Failed ||
                               (output.kind == TrackingWorkKind::Initialized && !approved)) s->pending.reset();
                }
                s->busy = false;
            }
            if (failure_window && failure_message) PostMessageW(failure_window,failure_message,0,0);
            s->changed.notify_all();
        }
        backend.reset();
        { std::lock_guard<std::mutex> lock(s->mutex); s->pending.reset(); s->event.reset(); s->busy = false; s->done = true; }
        s->changed.notify_all();
    }
};

TrackingWorker::TrackingWorker(TrackingBackendFactory factory, TrackingClock clock) : state_(std::make_shared<State>()), thread_(std::make_unique<Thread>()) {
    state_->factory = factory ? std::move(factory) : [] { return std::make_unique<NativeBackend>(); };
    state_->clock = std::move(clock);
    thread_->value = std::thread(&State::run,state_);
}
TrackingWorker::~TrackingWorker() {
    request_close();
    if (thread_->value.joinable()) {
        if (finished()) thread_->value.join(); else thread_->value.detach();
    }
}
HRESULT TrackingWorker::prepare(std::uint64_t generation) {
    std::shared_ptr<CandidateCancellation> old;
    try {
        auto cancellation = std::make_shared<CandidateCancellation>();
        {
            std::lock_guard<std::mutex> lock(state_->mutex);
            if (state_->closing) return kCanceled;
            if (!generation || generation <= state_->last_generation) return kMismatch;
            old = std::move(state_->cancellation); state_->cancellation = cancellation;
            state_->generation = state_->last_generation = generation;
            State::Job job; job.generation = generation; job.cancel = std::move(cancellation);
            state_->pending = std::move(job); state_->event.reset(); state_->ack.reset();
        }
        if (old) old->cancel();
        state_->changed.notify_all(); return S_OK;
    } catch (const std::bad_alloc&) { return E_OUTOFMEMORY; }
}
HRESULT TrackingWorker::initialize(std::uint64_t generation, std::shared_ptr<const VideoFrame> frame, const TrackingBinding& binding) {
    if (!frame) return E_INVALIDARG;
    try {
        State::Job job; job.kind = State::Kind::Initialize; job.generation = generation; job.frame = std::move(frame); job.binding = binding;
        bool found = false;
        for (unsigned i=0;i<job.frame->source_count && i<job.frame->sources.size();++i)
            if (job.frame->sources[i].slot == binding.slot && job.frame->sources[i].sequence) { job.source=job.frame->sources[i]; found=true; break; }
        if (!found) return E_INVALIDARG;
        std::lock_guard<std::mutex> lock(state_->mutex);
        if (state_->closing || state_->generation != generation) return kMismatch;
        if (state_->pending) return HRESULT_FROM_WIN32(ERROR_BUSY);
        job.cancel = state_->cancellation; state_->binding = binding; state_->pending = std::move(job);
        state_->changed.notify_all(); return S_OK;
    } catch (const std::bad_alloc&) { return E_OUTOFMEMORY; }
}
HRESULT TrackingWorker::submit(std::uint64_t generation, std::shared_ptr<const VideoFrame> frame, const VideoFrameSource& source) {
    if (!frame) return E_INVALIDARG;
    try {
        State::Job job; job.kind = State::Kind::Evaluate; job.generation = generation; job.frame = std::move(frame); job.source = source;
        std::lock_guard<std::mutex> lock(state_->mutex);
        if (state_->closing || state_->generation != generation) return kMismatch;
        if (state_->pending && state_->pending->kind != State::Kind::Evaluate) return HRESULT_FROM_WIN32(ERROR_BUSY);
        job.cancel = state_->cancellation; job.binding = state_->binding; state_->pending = std::move(job);
        state_->changed.notify_all(); return S_OK;
    } catch (const std::bad_alloc&) { return E_OUTOFMEMORY; }
}
bool TrackingWorker::poll(TrackingWorkEvent& event) {
    std::lock_guard<std::mutex> lock(state_->mutex);
    if (!state_->event) return false;
    event = std::move(*state_->event); state_->event.reset(); return true;
}
HRESULT TrackingWorker::acknowledge(std::uint64_t generation, std::uint64_t sequence, bool accepted) {
    std::lock_guard<std::mutex> lock(state_->mutex);
    if (state_->closing || state_->generation != generation || !state_->awaiting ||
        state_->awaiting_sequence != sequence || state_->ack) return kMismatch;
    state_->ack = State::Ack{generation,sequence,accepted}; state_->changed.notify_all(); return S_OK;
}
void TrackingWorker::cancel() {
    std::shared_ptr<CandidateCancellation> cancellation;
    {
        std::lock_guard<std::mutex> lock(state_->mutex);
        cancellation = std::move(state_->cancellation); state_->generation = 0;
        state_->pending.reset(); state_->event.reset(); state_->ack.reset();
    }
    if (cancellation) cancellation->cancel();
    state_->changed.notify_all();
}
void TrackingWorker::request_close() {
    { std::lock_guard<std::mutex> lock(state_->mutex); state_->closing = true; state_->completion_window=nullptr;state_->completion_message=0; }
    cancel();
}
void TrackingWorker::set_completion_window(HWND window,UINT message) {
    std::lock_guard<std::mutex> lock(state_->mutex);
    if (!state_->closing) {state_->completion_window=window;state_->completion_message=message;}
}
bool TrackingWorker::finished() const { std::lock_guard<std::mutex> lock(state_->mutex); return state_->done; }
bool TrackingWorker::join_for(unsigned timeout_ms) {
    std::unique_lock<std::mutex> lock(state_->mutex);
    if (!state_->changed.wait_for(lock,std::chrono::milliseconds(timeout_ms),[&]{return state_->done;})) return false;
    lock.unlock(); if (thread_->value.joinable()) thread_->value.join(); return true;
}
TrackingWorkerStats TrackingWorker::stats() const {
    std::lock_guard<std::mutex> lock(state_->mutex);
    return {state_->busy,state_->awaiting,state_->done,state_->pending && state_->pending->frame ? 1U : 0U,
            state_->running_frames,state_->result_frames};
}
}
