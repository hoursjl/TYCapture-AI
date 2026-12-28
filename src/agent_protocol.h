#pragma once

#include "image_encode.h"
#include <cstdint>
#include <array>
#include <string_view>
#include <string>

namespace tycapture {

// ResetControl is internal to the camera settings dialog.
enum class AgentCommandKind { Status, Fault, Devices, Device, Start, Stop, Formats, CurrentFormat, SetFormat, Frame, GetControl, SetControl, ListControls, Split, ResetControl, Target, Tracks, Metrics, AutoTune, UndoTune };
enum class ControlKind { VideoProcAmp, Camera };

struct ControlDefinition { std::string_view name; long id; ControlKind kind; };
const std::array<ControlDefinition, 17>& agent_control_definitions();

struct AgentCommand {
    AgentCommandKind kind = AgentCommandKind::Status;
    ImageFormat format = ImageFormat::Png;
    GUID category = PIN_CATEGORY_CAPTURE;
    std::uint64_t max_age_ms = 2000;
    std::uint64_t expected_session = 0;
    bool wait_for_new = false;
    bool target_frame = false;
    bool track_frame = false;
    std::uint64_t track_id = 0;
    std::uint64_t target_revision = 0;
    std::uint64_t after_sequence = 0, wait_ms = 0;
    std::string encoded_device_id;
    int format_index = 0;
    ControlKind control_kind = ControlKind::VideoProcAmp;
    long property = 0;
    long value = 0;
    long flags = 0;
};

bool parse_agent_command(std::string_view input, AgentCommand& result);
std::string format_agent_fault(bool present, const GraphFault& fault);

}
