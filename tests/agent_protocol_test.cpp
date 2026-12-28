#include "agent_protocol.h"
#include <cassert>

int main() {
    tycapture::AgentCommand command{};
    assert(tycapture::parse_agent_command("METRICS 41", command));
    assert(command.kind == tycapture::AgentCommandKind::Metrics && command.expected_session == 41);
    assert(tycapture::parse_agent_command("AUTOTUNE 42", command));
    assert(command.kind == tycapture::AgentCommandKind::AutoTune && command.expected_session == 42);
    assert(tycapture::parse_agent_command("AUTOTUNE UNDO 43", command));
    assert(command.kind == tycapture::AgentCommandKind::UndoTune && command.expected_session == 43);
    for (const char* invalid : {"METRICS", "METRICS 0", "METRICS 1 2", "AUTOTUNE", "AUTOTUNE -1", "AUTOTUNE 1 UNDO",
        "AUTOTUNE UNDO", "AUTOTUNE UNDO 0", "AUTOTUNE UNDO 18446744073709551616", "AUTOTUNE UNDO 1 2"}) {
        assert(!tycapture::parse_agent_command(invalid, command));
    }
    // Versioned target frames must require a session and target revision.
    assert(tycapture::parse_agent_command("TARGET GET 42", command));
    assert(tycapture::parse_agent_command("FRAME TARGET PNG 2000 42 7", command));
    assert(tycapture::parse_agent_command("FRAME TARGET NEXT JPEG 2000 42 7 100 5000", command));
    assert(!tycapture::parse_agent_command("TARGET GET 0", command));
    assert(!tycapture::parse_agent_command("FRAME TARGET PNG 2000 42 0", command));
    assert(!tycapture::parse_agent_command("FRAME TARGET NEXT JPEG 2000 42 7 100 10001", command));
    assert(tycapture::parse_agent_command("STATUS", command));
    assert(command.kind == tycapture::AgentCommandKind::Status);
    assert(tycapture::parse_agent_command("FAULT", command));
    assert(command.kind == tycapture::AgentCommandKind::Fault);
    tycapture::GraphFault fault{};
    assert(tycapture::format_agent_fault(false, fault) == "OK FAULT present=0\n");
    fault.kind = tycapture::GraphFaultKind::StreamError;
    fault.reason = STG_E_MEDIUMFULL;
    fault.during_recording = true;
    assert(tycapture::format_agent_fault(true, fault) == "OK FAULT present=1 kind=stream_error hr=0x80030070 recording=1\n");
    assert(tycapture::parse_agent_command("DEVICES", command));
    assert(command.kind == tycapture::AgentCommandKind::Devices);
    assert(tycapture::parse_agent_command("SPLIT", command));
    assert(command.kind == tycapture::AgentCommandKind::Split);
    assert(!tycapture::parse_agent_command("SPLIT STATUS", command));
    assert(tycapture::parse_agent_command("START QGRldmljZQ==", command));
    assert(command.kind == tycapture::AgentCommandKind::Start && command.encoded_device_id == "QGRldmljZQ==");
    assert(tycapture::parse_agent_command("STOP 42", command));
    assert(command.kind == tycapture::AgentCommandKind::Stop && command.expected_session == 42);
    assert(!tycapture::parse_agent_command("STOP 0", command));
    assert(!tycapture::parse_agent_command("START $$$", command));
    assert(tycapture::parse_agent_command("DEVICE", command));
    assert(command.kind == tycapture::AgentCommandKind::Device);
    assert(tycapture::parse_agent_command("FORMATS CAPTURE", command));
    assert(command.kind == tycapture::AgentCommandKind::Formats && command.category == PIN_CATEGORY_CAPTURE);
    assert(tycapture::parse_agent_command("FORMATS PREVIEW", command));
    assert(command.kind == tycapture::AgentCommandKind::Formats && command.category == PIN_CATEGORY_PREVIEW);
    assert(!tycapture::parse_agent_command("FORMATS AUDIO", command));
    assert(tycapture::parse_agent_command("FORMAT CURRENT CAPTURE", command));
    assert(command.kind == tycapture::AgentCommandKind::CurrentFormat && command.category == PIN_CATEGORY_CAPTURE);
    assert(tycapture::parse_agent_command("FORMAT SET CAPTURE 12 3", command));
    assert(command.kind == tycapture::AgentCommandKind::SetFormat && command.expected_session == 12 && command.format_index == 3);
    assert(!tycapture::parse_agent_command("FORMAT SET CAPTURE 0 3", command));
    assert(!tycapture::parse_agent_command("FORMAT SET CAPTURE 12 -1", command));
    assert(!tycapture::parse_agent_command("FORMAT SET CAPTURE 12 4096", command));
    assert(tycapture::parse_agent_command("FRAME PNG 2000", command));
    assert(command.kind == tycapture::AgentCommandKind::Frame && command.format == tycapture::ImageFormat::Png && command.max_age_ms == 2000);
    assert(tycapture::parse_agent_command("FRAME PNG 2000 42", command) && command.expected_session == 42);
    assert(!tycapture::parse_agent_command("FRAME PNG 2000 0", command));
    assert(tycapture::parse_agent_command("FRAME NEXT PNG 2000 42 100 5000", command));
    assert(command.wait_for_new && command.expected_session == 42 && command.after_sequence == 100 && command.wait_ms == 5000);
    assert(!tycapture::parse_agent_command("FRAME NEXT PNG 2000 0 100 5000", command));
    assert(!tycapture::parse_agent_command("FRAME NEXT PNG 2000 42 100 10001", command));
    assert(tycapture::parse_agent_command("CONTROL GET brightness", command));
    assert(tycapture::parse_agent_command("CONTROL LIST 42", command));
    assert(command.kind == tycapture::AgentCommandKind::ListControls && command.expected_session == 42);
    assert(!tycapture::parse_agent_command("CONTROL LIST 0", command));
    assert(!tycapture::parse_agent_command("CONTROL LIST", command));
    for (const auto& definition : tycapture::agent_control_definitions()) {
        const std::string text = std::string("CONTROL GET ") + std::string(definition.name);
        assert(tycapture::parse_agent_command(text, command));
        assert(command.property == definition.id && command.control_kind == definition.kind);
    }
    assert(tycapture::parse_agent_command("CONTROL GET brightness", command));
    assert(command.kind == tycapture::AgentCommandKind::GetControl && command.property == VideoProcAmp_Brightness && command.control_kind == tycapture::ControlKind::VideoProcAmp);
    assert(tycapture::parse_agent_command("CONTROL GET 42 brightness", command) && command.expected_session == 42 && command.property == VideoProcAmp_Brightness);
    assert(!tycapture::parse_agent_command("CONTROL GET 0 brightness", command));
    assert(tycapture::parse_agent_command("CONTROL SET 42 exposure -5 auto", command) && command.expected_session == 42 && command.control_kind == tycapture::ControlKind::Camera);
    assert(!tycapture::parse_agent_command("CONTROL SET 0 exposure -5 auto", command));
    assert(tycapture::parse_agent_command("CONTROL SET contrast -12 manual", command));
    assert(command.kind == tycapture::AgentCommandKind::SetControl && command.property == VideoProcAmp_Contrast && command.value == -12 && command.flags == VideoProcAmp_Flags_Manual);
    assert(tycapture::parse_agent_command("CONTROL SET exposure -5 auto", command));
    assert(command.property == CameraControl_Exposure && command.control_kind == tycapture::ControlKind::Camera && command.value == -5 && command.flags == CameraControl_Flags_Auto);
    assert(tycapture::parse_agent_command("CONTROL GET pan", command) && command.property == CameraControl_Pan);
    assert(tycapture::parse_agent_command("CONTROL GET tilt", command) && command.property == CameraControl_Tilt);
    assert(tycapture::parse_agent_command("CONTROL GET roll", command) && command.property == CameraControl_Roll);
    assert(tycapture::parse_agent_command("CONTROL GET zoom", command) && command.property == CameraControl_Zoom);
    assert(tycapture::parse_agent_command("CONTROL GET iris", command) && command.property == CameraControl_Iris);
    assert(tycapture::parse_agent_command("CONTROL GET focus", command) && command.property == CameraControl_Focus);
    assert(!tycapture::parse_agent_command("CONTROL SET brightness 2147483648 manual", command));
    assert(!tycapture::parse_agent_command("CONTROL SET brightness 2 invalid", command));
    assert(!tycapture::parse_agent_command("FRAME PNG 60001", command));
    assert(!tycapture::parse_agent_command("FRAME PNG -1", command));
    assert(!tycapture::parse_agent_command("STATUS extra", command));
    assert(!tycapture::parse_agent_command("CONTROL GET brightness\n", command));
}
