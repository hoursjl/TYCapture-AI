#include "agent_dispatch.h"
#include "camera_control_settings.h"
#include "identity_codec.h"
#include <new>

using Microsoft::WRL::ComPtr;

namespace tycapture {

static_assert(CameraControl_Flags_Auto == VideoProcAmp_Flags_Auto && CameraControl_Flags_Manual == VideoProcAmp_Flags_Manual,
              "Camera and video control mode flags must match");

HRESULT execute_agent_command(Preview& preview, const AgentCommand& command, AgentResponse& response, HWND parent) {
    const auto check_session = [&]() -> HRESULT {
        if (!command.expected_session) return S_OK;
        if (!preview.running()) return VFW_E_NOT_CONNECTED;
        return preview.session_id() == command.expected_session ? S_OK : HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);
    };
    const bool reset_control = command.kind == AgentCommandKind::ResetControl;
    const bool check_control_session = command.kind == AgentCommandKind::GetControl || command.kind == AgentCommandKind::SetControl ||
        reset_control || command.kind == AgentCommandKind::ListControls || command.kind == AgentCommandKind::Frame;
    if (reset_control && !command.expected_session) return E_INVALIDARG;
    if (check_control_session) {
        const HRESULT check = check_session();
        if (FAILED(check)) return check;
    }
    AgentResponse result{};
    result.running = preview.running();
    result.device_id = preview.device_id();
    result.session_id = preview.session_id();
    HRESULT hr = S_OK;
    switch (command.kind) {
    case AgentCommandKind::Status:
        break;
    case AgentCommandKind::Fault:
        result.has_fault = preview.has_graph_fault();
        if (result.has_fault) result.fault = preview.graph_fault();
        break;
    case AgentCommandKind::Devices:
        try { result.devices = enumerate_video_devices(); }
        catch (...) { return E_FAIL; }
        break;
    case AgentCommandKind::Start: {
        if (!IsWindow(parent)) return E_INVALIDARG;
        if (preview.running()) return VFW_E_WRONG_STATE;
        std::wstring id;
        hr = decode_identity(command.encoded_device_id, id);
        if (FAILED(hr)) return hr;
        bool found = false;
        try { for (const auto& item : enumerate_video_devices()) if (item.id == id) { found = true; break; } }
        catch (...) { return E_FAIL; }
        if (!found) return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
        hr = preview.start(id, parent);
        if (SUCCEEDED(hr)) {
            result.running = true;
            result.device_id = preview.device_id();
            result.session_id = preview.session_id();
        }
        break;
    }
    case AgentCommandKind::Stop:
        hr = preview.stop_session(command.expected_session);
        if (SUCCEEDED(hr)) { result.running = false; result.device_id.clear(); result.session_id = 0; }
        break;
    case AgentCommandKind::Device:
        if (!result.running) hr = VFW_E_NOT_CONNECTED;
        break;
    case AgentCommandKind::Formats:
        hr = preview.get_stream_formats(command.category, result.formats);
        break;
    case AgentCommandKind::CurrentFormat:
        hr = preview.get_stream_format(command.category, result.stream_format);
        break;
    case AgentCommandKind::SetFormat:
        hr = preview.set_stream_format(command.category, command.format_index, command.expected_session);
        if (SUCCEEDED(hr)) {
            result.session_id = preview.session_id();
            hr = preview.get_stream_format(command.category, result.stream_format);
        }
        break;
    case AgentCommandKind::GetControl:
        hr = command.control_kind == ControlKind::Camera ? preview.get_camera_control(command.property, result.control)
            : preview.get_video_control(command.property, result.control);
        break;
    case AgentCommandKind::ListControls:
        if (!command.expected_session) return E_INVALIDARG;
        try {
            result.controls.reserve(agent_control_definitions().size());
            for (const auto& definition : agent_control_definitions()) {
                AgentControlResult item{};
                item.definition = definition;
                item.hr = definition.kind == ControlKind::Camera ? preview.get_camera_control(definition.id, item.control)
                    : preview.get_video_control(definition.id, item.control);
                hr = check_session();
                if (FAILED(hr)) return hr;
                result.controls.push_back(item);
            }
        } catch (const std::bad_alloc&) { return E_OUTOFMEMORY; }
        break;
    case AgentCommandKind::SetControl:
    case AgentCommandKind::ResetControl: {
        VideoControl current{};
        hr = command.control_kind == ControlKind::Camera ? preview.get_camera_control(command.property, current)
            : preview.get_video_control(command.property, current);
        if (FAILED(hr)) break;
        hr = check_session();
        if (FAILED(hr)) break;
        const long value = reset_control ? current.default_value : command.value;
        const long flags = reset_control ? default_control_mode(current) : command.flags;
        if ((flags != VideoProcAmp_Flags_Manual && flags != VideoProcAmp_Flags_Auto) ||
            (current.capabilities & flags) == 0) return E_INVALIDARG;
        if (flags == VideoProcAmp_Flags_Manual && !valid_manual_control_value(current, value)) return E_INVALIDARG;
        hr = command.control_kind == ControlKind::Camera ? preview.set_camera_control(command.property, value, flags)
            : preview.set_video_control(command.property, value, flags);
        if (SUCCEEDED(hr)) hr = command.control_kind == ControlKind::Camera ? preview.get_camera_control(command.property, result.control)
            : preview.get_video_control(command.property, result.control);
        if (reset_control && SUCCEEDED(hr)) {
            hr = check_session();
            if (FAILED(hr)) break;
            if (result.control.flags != flags || (flags == VideoProcAmp_Flags_Manual && result.control.value != value)) {
                hr = E_FAIL;
                break;
            }
            result.control_save_status = preview.remember_camera_control(command.control_kind, command.property, value, flags);
        }
        break;
    }
    case AgentCommandKind::Split:
        return E_NOTIMPL;
    case AgentCommandKind::Frame: {
        // Automatic crops require the pipe's immutable controller lease.
        if (command.track_frame) return VFW_E_WRONG_STATE;
        if (command.wait_for_new) return E_NOTIMPL;
        VideoFrame frame{};
        hr = preview.get_frame(frame, command.max_age_ms);
        if (FAILED(hr)) break;
        ComPtr<IStream> stream;
        hr = CreateStreamOnHGlobal(nullptr, TRUE, &stream);
        if (SUCCEEDED(hr)) hr = encode_image(frame, command.format, stream.Get());
        STATSTG stat{};
        if (SUCCEEDED(hr)) hr = stream->Stat(&stat, STATFLAG_NONAME);
        if (SUCCEEDED(hr) && stat.cbSize.QuadPart > 256ULL * 1024 * 1024) hr = E_OUTOFMEMORY;
        LARGE_INTEGER zero{};
        if (SUCCEEDED(hr)) hr = stream->Seek(zero, STREAM_SEEK_SET, nullptr);
        if (SUCCEEDED(hr)) {
            try { result.image.resize(static_cast<size_t>(stat.cbSize.QuadPart)); }
            catch (const std::bad_alloc&) { return E_OUTOFMEMORY; }
            ULONG read = 0;
            hr = stream->Read(result.image.data(), static_cast<ULONG>(result.image.size()), &read);
            if (SUCCEEDED(hr) && read != result.image.size()) hr = STG_E_READFAULT;
        }
        result.width = frame.width;
        result.height = frame.height;
        result.sequence = frame.sequence;
        result.received_utc = frame.received_utc;
        break;
    }
    default: return E_INVALIDARG;
    }
    if (SUCCEEDED(hr) && check_control_session) hr = check_session();
    if (SUCCEEDED(hr)) response = std::move(result);
    return hr;
}

}
