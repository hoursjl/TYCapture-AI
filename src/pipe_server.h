#pragma once

#include "agent_dispatch.h"
#include "agent_frame_worker.h"
#include "split_capture.h"
#include "focus_target.h"
#include "tracking_controller.h"
#include "auto_tracking_controller.h"
#include <memory>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace tycapture {

class AutoTuneSession;
struct AutoTuneRequest;

// Named pipe endpoint for agent clients. Several clients may stay connected at the
// same time and every connection is bounded by its own idle and cycle deadlines, so a
// stalled client can never block the others.
class PipeServer {
public:
    struct Options {
        unsigned int max_connections = 8;
        std::uint64_t idle_timeout_ms = 15000;
        std::uint64_t cycle_timeout_ms = 30000;
        std::wstring log_path;
    };
    ~PipeServer();
    explicit PipeServer(AgentFrameWorker::Encode encode = {}, Options options = {});
    PipeServer(const PipeServer&) = delete;
    PipeServer& operator=(const PipeServer&) = delete;
    HRESULT start(const std::wstring& name);
    void tick(Preview& preview, HWND parent = nullptr, SplitCapture* split = nullptr, FocusTarget* target = nullptr,
              TrackingController* tracking = nullptr, AutoTrackingController* automatic = nullptr, AutoTuneSession* tune = nullptr);
    void stop();
    unsigned int capacity() const { return options_.max_connections; }
private:
    enum class State { Listening, Reading, WaitingFrame, WaitingTune, Processing, Writing, AwaitingAck };
    struct Connection {
        explicit Connection(AgentFrameWorker::Encode encode) : worker(std::move(encode)) {}
        HANDLE pipe = INVALID_HANDLE_VALUE;
        State state = State::Listening;
        std::uint64_t activity = 0;
        std::uint64_t cycle_deadline = 0;
        std::string request;
        std::string header;
        std::vector<unsigned char> image;
        size_t offset = 0;
        ImageFormat pending_format = ImageFormat::Png;
        AgentCommand pending_frame{};
        FocusTargetSnapshot target_snapshot{};
        std::shared_ptr<const TrackingTargetLease> target_lease;
        std::shared_ptr<const AutoTrackLease> auto_lease;
        std::uint64_t auto_capture_session=0,auto_capture_geometry=0;
        bool auto_capture_split=false;
        bool encoding_target = false;
        std::uint64_t frame_deadline = 0;
        AgentFrameWorker worker;
        std::shared_ptr<AutoTuneRequest> tune_request;
    };
    void reset(Connection& connection);
    void respond(Connection& connection, Preview& preview, HWND parent, SplitCapture* split);
    void respond_tune(Connection& connection, const AgentCommand& command);
    void respond_json(Connection& connection, const char* kind, const std::string& json);
    void respond_error(Connection& connection, HRESULT hr);
    void finish_frame(Connection& connection, Preview& preview, AgentFrameResult result);
    void finish_split_frame(Connection& connection, SplitCapture& split, AgentFrameResult result);
    void start_frame(Connection& connection, Preview& preview, SplitCapture* split);
    HRESULT prepare_target_frame(Connection& connection, VideoFrame& frame, bool split,
                                 std::uint64_t session, std::uint64_t geometry);
    HRESULT check_target(const Connection& connection, bool split, std::uint64_t session, std::uint64_t geometry) const;
    HRESULT append_target_header(std::ostringstream& text, const Connection& connection) const;
    void synchronize_automatic_domain(Preview& preview, SplitCapture* split);
    void note(const char* event, const char* detail);
    Options options_;
    AgentFrameWorker::Encode encode_;
    AutoTuneSession* tune_ = nullptr;
    FocusTarget* target_ = nullptr;
    TrackingController* tracking_ = nullptr;
    AutoTrackingController* automatic_ = nullptr;
    AutoTrackingController* auto_domain_controller_ = nullptr;
    std::uint64_t auto_domain_session_=0,auto_domain_geometry_=0;
    bool auto_domain_split_=false,auto_domain_paused_=false;
    std::wstring auto_domain_source_;
    HWND completion_window_ = nullptr;
    std::vector<std::unique_ptr<Connection>> connections_;
};

}
