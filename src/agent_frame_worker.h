#pragma once

#include "image_encode.h"
#include <functional>
#include <mutex>
#include <thread>

namespace tycapture {
inline constexpr UINT kAgentFrameReadyMessage=WM_APP+6;
struct AgentFrameResult {
    HRESULT hr = E_PENDING;
    long width = 0, height = 0;
    std::uint64_t sequence = 0, received_utc = 0, session = 0;
    std::wstring device_id;
    std::vector<unsigned char> image;
};

class AgentFrameWorker {
public:
    using Encode = std::function<HRESULT(const VideoFrame&, ImageFormat, std::vector<unsigned char>&)>;
    explicit AgentFrameWorker(Encode encode = {});
    ~AgentFrameWorker();
    AgentFrameWorker(const AgentFrameWorker&) = delete;
    AgentFrameWorker& operator=(const AgentFrameWorker&) = delete;
    HRESULT start(VideoFrame frame, ImageFormat format, std::uint64_t session, std::wstring device_id,
                  HWND completion_window = nullptr, UINT completion_message = 0);
    bool poll(AgentFrameResult& result);
private:
    Encode encode_;
    std::mutex mutex_;
    std::thread thread_;
    bool outstanding_ = false, completed_ = false;
    AgentFrameResult result_;
};
}
