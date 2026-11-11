#pragma once

#include "agent_dispatch.h"
#include "agent_frame_worker.h"
#include "split_capture.h"
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace tycapture {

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
    void tick(Preview& preview, HWND parent = nullptr, SplitCapture* split = nullptr);
    void stop();
    unsigned int capacity() const { return options_.max_connections; }
private:
    enum class State { Listening, Reading, WaitingFrame, Processing, Writing, AwaitingAck };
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
        std::uint64_t frame_deadline = 0;
        AgentFrameWorker worker;
    };
    void reset(Connection& connection);
    void respond(Connection& connection, Preview& preview, HWND parent, SplitCapture* split);
    void respond_error(Connection& connection, HRESULT hr);
    void finish_frame(Connection& connection, Preview& preview, AgentFrameResult result);
    void finish_split_frame(Connection& connection, SplitCapture& split, AgentFrameResult result);
    void start_frame(Connection& connection, Preview& preview, SplitCapture* split);
    void note(const char* event, const char* detail);
    Options options_;
    AgentFrameWorker::Encode encode_;
    std::vector<std::unique_ptr<Connection>> connections_;
};

}