#include "agent_protocol.h"
#include <array>
#include <charconv>
#include <iomanip>
#include <sstream>

namespace tycapture {
const std::array<ControlDefinition, 17>& agent_control_definitions() {
    static const std::array<ControlDefinition, 17> entries{{
        {"brightness", VideoProcAmp_Brightness, ControlKind::VideoProcAmp}, {"contrast", VideoProcAmp_Contrast, ControlKind::VideoProcAmp},
        {"hue", VideoProcAmp_Hue, ControlKind::VideoProcAmp}, {"saturation", VideoProcAmp_Saturation, ControlKind::VideoProcAmp},
        {"sharpness", VideoProcAmp_Sharpness, ControlKind::VideoProcAmp}, {"gamma", VideoProcAmp_Gamma, ControlKind::VideoProcAmp},
        {"color_enable", VideoProcAmp_ColorEnable, ControlKind::VideoProcAmp}, {"white_balance", VideoProcAmp_WhiteBalance, ControlKind::VideoProcAmp},
        {"backlight", VideoProcAmp_BacklightCompensation, ControlKind::VideoProcAmp}, {"gain", VideoProcAmp_Gain, ControlKind::VideoProcAmp},
        {"pan", CameraControl_Pan, ControlKind::Camera}, {"tilt", CameraControl_Tilt, ControlKind::Camera},
        {"roll", CameraControl_Roll, ControlKind::Camera}, {"zoom", CameraControl_Zoom, ControlKind::Camera},
        {"exposure", CameraControl_Exposure, ControlKind::Camera}, {"iris", CameraControl_Iris, ControlKind::Camera},
        {"focus", CameraControl_Focus, ControlKind::Camera}
    }};
    return entries;
}
namespace {

bool property_id(std::string_view name, long& id, ControlKind& kind) {
    for (const auto& entry : agent_control_definitions()) if (entry.name == name) { id = entry.id; kind = entry.kind; return true; }
    return false;
}

template <class T> bool number(std::string_view text, T& value) {
    if (text.empty()) return false;
    const auto parsed = std::from_chars(text.data(), text.data() + text.size(), value);
    return parsed.ec == std::errc{} && parsed.ptr == text.data() + text.size();
}

}

bool parse_agent_command(std::string_view input, AgentCommand& result) {
    if (input.empty() || input.size() > 1024) return false;
    std::array<std::string_view, 9> fields{};
    size_t count = 0;
    while (!input.empty()) {
        if (count == fields.size()) return false;
        const size_t end = input.find(' ');
        fields[count++] = input.substr(0, end);
        if (fields[count - 1].empty()) return false;
        if (end == std::string_view::npos) break;
        input.remove_prefix(end + 1);
        if (input.empty()) return false;
    }
    AgentCommand parsed{};
    if (count == 2 && (fields[0] == "METRICS" || fields[0] == "AUTOTUNE")) {
        parsed.kind = fields[0] == "METRICS" ? AgentCommandKind::Metrics : AgentCommandKind::AutoTune;
        if (!number(fields[1], parsed.expected_session) || !parsed.expected_session) return false;
    } else if (count == 3 && fields[0] == "AUTOTUNE" && fields[1] == "UNDO") {
        parsed.kind = AgentCommandKind::UndoTune;
        if (!number(fields[2], parsed.expected_session) || !parsed.expected_session) return false;
    } else if (count == 2 && fields[0] == "TRACKS" && fields[1] == "GET") {
        parsed.kind = AgentCommandKind::Tracks;
    } else if ((count == 6 || count == 9) && fields[0] == "FRAME" && fields[1] == "TRACK") {
        parsed.kind = AgentCommandKind::Frame;
        parsed.track_frame = true;
        parsed.wait_for_new = count == 9;
        if (!number(fields[2], parsed.track_id) || !parsed.track_id) return false;
        if (fields[3] == "PNG") parsed.format = ImageFormat::Png;
        else if (fields[3] == "JPEG") parsed.format = ImageFormat::Jpeg;
        else if (fields[3] == "BMP") parsed.format = ImageFormat::Bmp;
        else return false;
        if (!number(fields[4], parsed.max_age_ms) || parsed.max_age_ms > 300 ||
            !number(fields[5], parsed.expected_session) || !parsed.expected_session) return false;
        if (parsed.wait_for_new && (fields[6] != "NEXT" || !number(fields[7], parsed.after_sequence) ||
            !number(fields[8], parsed.wait_ms) || parsed.wait_ms > 10000)) return false;
    } else if (count == 1 && fields[0] == "STATUS") {
        parsed.kind = AgentCommandKind::Status;
    } else if (count == 1 && fields[0] == "FAULT") {
        parsed.kind = AgentCommandKind::Fault;
    } else if (count == 1 && fields[0] == "DEVICES") {
        parsed.kind = AgentCommandKind::Devices;
    } else if (count == 1 && fields[0] == "SPLIT") {
        parsed.kind = AgentCommandKind::Split;
    } else if (count == 2 && fields[0] == "START") {
        for (const char c : fields[1]) if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '+' || c == '/' || c == '=')) return false;
        parsed.kind = AgentCommandKind::Start;
        parsed.encoded_device_id = fields[1];
    } else if (count == 2 && fields[0] == "STOP") {
        parsed.kind = AgentCommandKind::Stop;
        if (!number(fields[1], parsed.expected_session) || !parsed.expected_session) return false;
    } else if (count == 1 && fields[0] == "DEVICE") {
        parsed.kind = AgentCommandKind::Device;
    } else if (count == 2 && fields[0] == "FORMATS") {
        parsed.kind = AgentCommandKind::Formats;
        if (fields[1] == "CAPTURE") parsed.category = PIN_CATEGORY_CAPTURE;
        else if (fields[1] == "PREVIEW") parsed.category = PIN_CATEGORY_PREVIEW;
        else return false;
    } else if (count == 3 && fields[0] == "FORMAT" && fields[1] == "CURRENT") {
        parsed.kind = AgentCommandKind::CurrentFormat;
        if (fields[2] == "CAPTURE") parsed.category = PIN_CATEGORY_CAPTURE;
        else if (fields[2] == "PREVIEW") parsed.category = PIN_CATEGORY_PREVIEW;
        else return false;
    } else if (count == 5 && fields[0] == "FORMAT" && fields[1] == "SET") {
        parsed.kind = AgentCommandKind::SetFormat;
        if (fields[2] == "CAPTURE") parsed.category = PIN_CATEGORY_CAPTURE;
        else if (fields[2] == "PREVIEW") parsed.category = PIN_CATEGORY_PREVIEW;
        else return false;
        if (!number(fields[3], parsed.expected_session) || parsed.expected_session == 0 ||
            !number(fields[4], parsed.format_index) || parsed.format_index < 0 || parsed.format_index > 4095) return false;
    } else if (count == 3 && fields[0] == "TARGET" && fields[1] == "GET") {
        parsed.kind = AgentCommandKind::Target;
        if (!number(fields[2], parsed.expected_session) || !parsed.expected_session) return false;
    } else if ((count == 6 || count == 9) && fields[0] == "FRAME" && fields[1] == "TARGET") {
        parsed.kind = AgentCommandKind::Frame;
        parsed.target_frame = true;
        parsed.wait_for_new = count == 9;
        if (parsed.wait_for_new && fields[2] != "NEXT") return false;
        const size_t offset = parsed.wait_for_new ? 3 : 2;
        if (fields[offset] == "PNG") parsed.format = ImageFormat::Png;
        else if (fields[offset] == "JPEG") parsed.format = ImageFormat::Jpeg;
        else if (fields[offset] == "BMP") parsed.format = ImageFormat::Bmp;
        else return false;
        if (!number(fields[offset + 1], parsed.max_age_ms) || parsed.max_age_ms > 60000 ||
            !number(fields[offset + 2], parsed.expected_session) || !parsed.expected_session ||
            !number(fields[offset + 3], parsed.target_revision) || !parsed.target_revision) return false;
        if (parsed.wait_for_new && (!number(fields[7], parsed.after_sequence) ||
            !number(fields[8], parsed.wait_ms) || parsed.wait_ms > 10000)) return false;
    } else if (count == 7 && fields[0] == "FRAME" && fields[1] == "NEXT") {
        parsed.kind = AgentCommandKind::Frame;
        parsed.wait_for_new = true;
        if (fields[2] == "PNG") parsed.format = ImageFormat::Png;
        else if (fields[2] == "JPEG") parsed.format = ImageFormat::Jpeg;
        else if (fields[2] == "BMP") parsed.format = ImageFormat::Bmp;
        else return false;
        if (!number(fields[3], parsed.max_age_ms) || parsed.max_age_ms > 60000 ||
            !number(fields[4], parsed.expected_session) || !parsed.expected_session ||
            !number(fields[5], parsed.after_sequence) || !number(fields[6], parsed.wait_ms) || parsed.wait_ms > 10000) return false;
    } else if ((count == 3 || count == 4) && fields[0] == "FRAME") {
        parsed.kind = AgentCommandKind::Frame;
        if (fields[1] == "PNG") parsed.format = ImageFormat::Png;
        else if (fields[1] == "JPEG") parsed.format = ImageFormat::Jpeg;
        else if (fields[1] == "BMP") parsed.format = ImageFormat::Bmp;
        else return false;
        if (!number(fields[2], parsed.max_age_ms) || parsed.max_age_ms > 60000) return false;
        if (count == 4 && (!number(fields[3], parsed.expected_session) || !parsed.expected_session)) return false;
    } else if (count == 3 && fields[0] == "CONTROL" && fields[1] == "LIST") {
        parsed.kind = AgentCommandKind::ListControls;
        if (!number(fields[2], parsed.expected_session) || !parsed.expected_session) return false;
    } else if ((count == 3 || count == 4) && fields[0] == "CONTROL" && fields[1] == "GET") {
        parsed.kind = AgentCommandKind::GetControl;
        if (count == 4 && (!number(fields[2], parsed.expected_session) || !parsed.expected_session)) return false;
        if (!property_id(fields[count - 1], parsed.property, parsed.control_kind)) return false;
    } else if ((count == 5 || count == 6) && fields[0] == "CONTROL" && fields[1] == "SET") {
        parsed.kind = AgentCommandKind::SetControl;
        if (count == 6 && (!number(fields[2], parsed.expected_session) || !parsed.expected_session)) return false;
        const size_t property = count - 3;
        if (!property_id(fields[property], parsed.property, parsed.control_kind) || !number(fields[property + 1], parsed.value)) return false;
        if (fields[property + 2] == "manual") parsed.flags = VideoProcAmp_Flags_Manual;
        else if (fields[property + 2] == "auto") parsed.flags = VideoProcAmp_Flags_Auto;
        else return false;
    } else return false;
    result = parsed;
    return true;
}

std::string format_agent_fault(bool present, const GraphFault& fault) {
    if (!present) return "OK FAULT present=0\n";
    const char* kind = fault.kind == GraphFaultKind::DeviceLost ? "device_lost" :
        fault.kind == GraphFaultKind::StreamEnded ? "stream_ended" :
        fault.kind == GraphFaultKind::MonitorError ? "monitor_error" : "stream_error";
    std::ostringstream text;
    text << "OK FAULT present=1 kind=" << kind << " hr=0x" << std::hex << std::uppercase << std::setfill('0')
         << std::setw(8) << static_cast<unsigned long>(fault.reason) << std::dec
         << " recording=" << (fault.during_recording ? 1 : 0) << '\n';
    return text.str();
}

}
