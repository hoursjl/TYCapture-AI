#include "agent_dispatch.h"
#include <cassert>

int main() {
    assert(SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)));
    {
        tycapture::Preview preview;
        tycapture::AgentCommand command{};
        tycapture::AgentResponse response{};
        assert(tycapture::parse_agent_command("STATUS", command));
        assert(SUCCEEDED(tycapture::execute_agent_command(preview, command, response)));
        assert(!response.running);
        assert(tycapture::parse_agent_command("FAULT", command));
        assert(SUCCEEDED(tycapture::execute_agent_command(preview, command, response)) && !response.has_fault);
        assert(tycapture::parse_agent_command("STOP 1", command));
        assert(tycapture::execute_agent_command(preview, command, response) == VFW_E_NOT_CONNECTED);
        assert(tycapture::parse_agent_command("CONTROL GET exposure", command));
        assert(tycapture::execute_agent_command(preview, command, response) == VFW_E_NOT_CONNECTED);
        assert(tycapture::parse_agent_command("CONTROL LIST 42", command));
        assert(tycapture::execute_agent_command(preview, command, response) == VFW_E_NOT_CONNECTED);
        assert(tycapture::parse_agent_command("CONTROL GET 42 exposure", command));
        assert(tycapture::execute_agent_command(preview, command, response) == VFW_E_NOT_CONNECTED);
        assert(tycapture::parse_agent_command("CONTROL SET focus 1 manual", command));
        assert(tycapture::execute_agent_command(preview, command, response) == VFW_E_NOT_CONNECTED);
        assert(tycapture::parse_agent_command("START QGRldmljZQ==", command));
        assert(tycapture::execute_agent_command(preview, command, response) == E_INVALIDARG);
        command = {};
        command.kind = tycapture::AgentCommandKind::ResetControl;
        assert(tycapture::execute_agent_command(preview, command, response) == E_INVALIDARG);
        command.expected_session = 42;
        assert(tycapture::execute_agent_command(preview, command, response) == VFW_E_NOT_CONNECTED);
        assert(!tycapture::parse_agent_command("CONTROL RESET 42 exposure", command));
        assert(tycapture::parse_agent_command("DEVICE", command));
        assert(tycapture::execute_agent_command(preview, command, response) == VFW_E_NOT_CONNECTED);
        assert(tycapture::parse_agent_command("FORMAT CURRENT CAPTURE", command));
        assert(tycapture::execute_agent_command(preview, command, response) == VFW_E_NOT_CONNECTED);
        assert(tycapture::parse_agent_command("FORMAT SET CAPTURE 1 0", command));
        assert(tycapture::execute_agent_command(preview, command, response) == VFW_E_NOT_CONNECTED);
        assert(tycapture::parse_agent_command("FORMATS CAPTURE", command));
        assert(tycapture::execute_agent_command(preview, command, response) == VFW_E_NOT_CONNECTED);
        assert(tycapture::parse_agent_command("FRAME PNG 2000", command));
        assert(tycapture::execute_agent_command(preview, command, response) == VFW_E_NOT_CONNECTED);
        assert(tycapture::parse_agent_command("CONTROL GET brightness", command));
        assert(tycapture::execute_agent_command(preview, command, response) == VFW_E_NOT_CONNECTED);
        assert(tycapture::parse_agent_command("CONTROL SET brightness 2 manual", command));
        assert(tycapture::execute_agent_command(preview, command, response) == VFW_E_NOT_CONNECTED);
    }
    CoUninitialize();
}
