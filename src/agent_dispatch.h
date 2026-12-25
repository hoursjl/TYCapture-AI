#pragma once

#include "agent_protocol.h"
#include "device_catalog.h"

namespace tycapture {

struct AgentControlResult {
    ControlDefinition definition{};
    HRESULT hr = E_FAIL;
    VideoControl control{};
};

struct AgentResponse {
    bool running = false;
    bool has_fault = false;
    GraphFault fault{};
    std::vector<VideoDevice> devices;
    std::wstring device_id;
    std::uint64_t session_id = 0;
    VideoControl control{};
    HRESULT control_save_status = S_OK;
    std::vector<AgentControlResult> controls;
    std::vector<StreamFormat> formats;
    StreamFormat stream_format{};
    long width = 0;
    long height = 0;
    std::uint64_t sequence = 0;
    std::uint64_t received_utc = 0;
    std::vector<unsigned char> image;
};

HRESULT execute_agent_command(Preview& preview, const AgentCommand& command, AgentResponse& response, HWND parent = nullptr);

}
