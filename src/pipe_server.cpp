#include "pipe_server.h"
#include "identity_codec.h"
#include "frame_crop.h"
#include <sddl.h>
#include <wincrypt.h>
#include <algorithm>
#include <iomanip>
#include <sstream>

namespace tycapture {
namespace {

HRESULT user_security(PSECURITY_DESCRIPTOR& descriptor) {
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) return HRESULT_FROM_WIN32(GetLastError());
    DWORD length = 0;
    GetTokenInformation(token, TokenUser, nullptr, 0, &length);
    std::vector<unsigned char> data(length);
    if (!length || !GetTokenInformation(token, TokenUser, data.data(), length, &length)) {
        const DWORD error = GetLastError();
        CloseHandle(token);
        return HRESULT_FROM_WIN32(error);
    }
    CloseHandle(token);
    LPWSTR sid = nullptr;
    if (!ConvertSidToStringSidW(reinterpret_cast<TOKEN_USER*>(data.data())->User.Sid, &sid)) return HRESULT_FROM_WIN32(GetLastError());
    const std::wstring acl = std::wstring(L"D:P(A;;GA;;;") + sid + L")(A;;GA;;;SY)";
    LocalFree(sid);
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(acl.c_str(), SDDL_REVISION_1, &descriptor, nullptr)) return HRESULT_FROM_WIN32(GetLastError());
    return S_OK;
}

// A large output buffer keeps a full frame inside one pipe write, so a slow reader
// never leaves the server crawling through a long partial transfer.
constexpr DWORD kOutBufferSize = 1024u * 1024u;
constexpr DWORD kInBufferSize = 8u * 1024u;
constexpr size_t kChunkLimit = 256u * 1024u;
constexpr size_t kRequestLimit = 1024;

}

PipeServer::~PipeServer() { stop(); }

PipeServer::PipeServer(AgentFrameWorker::Encode encode, Options options)
    : options_(std::move(options)), encode_(std::move(encode)) {}

HRESULT PipeServer::start(const std::wstring& name) {
    if (name.empty()) return E_INVALIDARG;
    if (!connections_.empty()) return VFW_E_WRONG_STATE;
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    HRESULT hr = user_security(descriptor);
    if (FAILED(hr)) return hr;
    SECURITY_ATTRIBUTES security{sizeof(security), descriptor, FALSE};
    const unsigned int count = options_.max_connections ? options_.max_connections : 1;
    std::vector<std::unique_ptr<Connection>> created;
    for (unsigned int index = 0; index < count; ++index) {
        auto connection = std::make_unique<Connection>(encode_);
        // Only the first instance may carry FILE_FLAG_FIRST_PIPE_INSTANCE.
        const DWORD flags = index == 0 ? FILE_FLAG_FIRST_PIPE_INSTANCE : 0;
        // The first instance declares how many instances the pipe may have in total.
        const DWORD max_instances = index == 0 ? count : 1;
        connection->pipe = CreateNamedPipeW(name.c_str(), PIPE_ACCESS_DUPLEX | flags,
                                           PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_NOWAIT | PIPE_REJECT_REMOTE_CLIENTS,
                                           max_instances, kOutBufferSize, kInBufferSize, 0, &security);
        if (connection->pipe == INVALID_HANDLE_VALUE) {
            const DWORD error = GetLastError();
            LocalFree(descriptor);
            for (auto& item : created) {
                if (item->pipe != INVALID_HANDLE_VALUE) { DisconnectNamedPipe(item->pipe); CloseHandle(item->pipe); }
            }
            return HRESULT_FROM_WIN32(error);
        }
        created.push_back(std::move(connection));
    }
    LocalFree(descriptor);
    connections_ = std::move(created);
    return S_OK;
}

void PipeServer::stop() {
    for (auto& connection : connections_) {
        if (connection->pipe != INVALID_HANDLE_VALUE) {
            DisconnectNamedPipe(connection->pipe);
            CloseHandle(connection->pipe);
            connection->pipe = INVALID_HANDLE_VALUE;
        }
    }
    connections_.clear();
}

void PipeServer::note(const char* event, const char* detail) {
    if (options_.log_path.empty()) return;
    HANDLE file = CreateFileW(options_.log_path.c_str(), FILE_APPEND_DATA,
                              FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return;
    // Keep the diagnostics file small: restart it once it grows past one megabyte.
    LARGE_INTEGER size{};
    if (GetFileSizeEx(file, &size) && size.QuadPart > 1024 * 1024) {
        LARGE_INTEGER zero{};
        SetFilePointerEx(file, zero, nullptr, FILE_BEGIN);
        SetEndOfFile(file);
    }
    SYSTEMTIME time{};
    GetLocalTime(&time);
    char line[256];
    const int length = _snprintf_s(line, sizeof(line), _TRUNCATE,
                                    "%04u-%02u-%02u %02u:%02u:%02u.%03u %s %s\n",
                                    time.wYear, time.wMonth, time.wDay, time.wHour, time.wMinute, time.wSecond,
                                    time.wMilliseconds, event, detail ? detail : "");
    DWORD written = 0;
    if (length > 0) WriteFile(file, line, static_cast<DWORD>(length), &written, nullptr);
    CloseHandle(file);
}

void PipeServer::reset(Connection& connection) {
    if (connection.pipe != INVALID_HANDLE_VALUE) DisconnectNamedPipe(connection.pipe);
    connection.state = State::Listening;
    connection.request.clear();
    connection.header.clear();
    connection.image.clear();
    connection.offset = 0;
}

void PipeServer::respond_error(Connection& connection, HRESULT hr) {
    std::ostringstream text;
    text << "ERR 0x" << std::hex << std::uppercase << std::setfill('0') << std::setw(8) << static_cast<unsigned long>(hr) << '\n';
    connection.header = text.str();
    connection.image.clear();
    connection.offset = 0;
    connection.state = State::Writing;
}

void PipeServer::finish_frame(Connection& connection, Preview& preview, AgentFrameResult result) {
    HRESULT hr = result.hr;
    if (SUCCEEDED(hr)) hr=check_target(connection,false,preview.session_id(),preview.geometry_revision());
    if (SUCCEEDED(hr) && !preview.running()) hr = VFW_E_NOT_CONNECTED;
    if (SUCCEEDED(hr) && preview.session_id() != result.session) hr = HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);
    std::string device;
    if (SUCCEEDED(hr)) hr = encode_identity(result.device_id, device);
    if (FAILED(hr)) { respond_error(connection, hr); return; }
    const char* format = connection.pending_format == ImageFormat::Png ? "PNG" : connection.pending_format == ImageFormat::Jpeg ? "JPEG" : "BMP";
    std::ostringstream text;
    text << "OK FRAME format=" << format << " width=" << result.width << " height=" << result.height
         << " sequence=" << result.sequence << " received_utc_filetime=" << result.received_utc
         << " session=" << result.session << " id_utf8_base64=" << device;
    append_target_header(text,connection);
    text << " length=" << result.image.size() << '\n';
    connection.header = text.str();
    connection.image = std::move(result.image);
    connection.offset = 0;
    connection.state = State::Writing;
}

void PipeServer::finish_split_frame(Connection& connection, SplitCapture& split, AgentFrameResult result) {
    HRESULT hr = result.hr;
    if (SUCCEEDED(hr)) hr=check_target(connection,true,split.session_id(),split.geometry_revision());
    if (SUCCEEDED(hr) && (!split.running() || split.session_id() != result.session)) hr = HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);
    if (FAILED(hr)) { respond_error(connection, hr); return; }
    const char* format = connection.pending_format == ImageFormat::Png ? "PNG" : connection.pending_format == ImageFormat::Jpeg ? "JPEG" : "BMP";
    std::ostringstream text;
    text << "OK FRAME format=" << format << " width=" << result.width << " height=" << result.height
         << " sequence=" << result.sequence << " received_utc_filetime=" << result.received_utc
         << " session=" << result.session << " id_utf8_base64=";
    std::string device;
    if (FAILED(encode_identity(L"TYcapture-AI:split", device))) { respond_error(connection, E_FAIL); return; }
    text << device;
    append_target_header(text,connection);
    text << " length=" << result.image.size() << '\n';
    connection.header = text.str();
    connection.image = std::move(result.image);
    connection.offset = 0;
    connection.state = State::Writing;
}

HRESULT PipeServer::check_target(const Connection& connection, bool split, std::uint64_t session, std::uint64_t geometry) const {
    if (!connection.pending_frame.target_frame) return S_OK;
    if (!target_ || (!target_->snapshot().active && target_->snapshot().reason.empty())) return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
    return target_->validate(split,session,geometry,connection.pending_frame.target_revision);
}

HRESULT PipeServer::prepare_target_frame(Connection& connection, VideoFrame& frame, bool split,
                                        std::uint64_t session, std::uint64_t geometry) {
    if (!connection.pending_frame.target_frame) return S_OK;
    HRESULT hr=check_target(connection,split,session,geometry);
    if (FAILED(hr)) return hr;
    connection.target_snapshot=target_->snapshot();
    const auto& target=connection.target_snapshot;
    if (frame.width != target.frame_width || frame.height != target.frame_height) {
        target_->invalidate("frame_size_changed");
        return HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);
    }
    VideoFrame cropped;
    hr=crop_frame(frame,target.roi,cropped);
    if (SUCCEEDED(hr)) frame=std::move(cropped);
    return hr;
}

void PipeServer::append_target_header(std::ostringstream& text, const Connection& connection) const {
    if (!connection.pending_frame.target_frame) return;
    const auto& t=connection.target_snapshot;
    std::string source;
    encode_identity(t.source_id,source);
    text << " target_revision=" << t.target_revision << " view_revision=" << t.view_revision
         << " frame_width=" << t.frame_width << " frame_height=" << t.frame_height
         << " roi_x=" << t.roi.left << " roi_y=" << t.roi.top
         << " roi_width=" << t.roi.right-t.roi.left << " roi_height=" << t.roi.bottom-t.roi.top
         << " slot=" << t.slot << " source_id_utf8_base64=" << source;
}

void PipeServer::start_frame(Connection& connection, Preview& preview, SplitCapture* split) {
    const auto& command = connection.pending_frame;
    const HRESULT target_hr=check_target(connection,split != nullptr,split ? split->session_id() : preview.session_id(),
                                         split ? split->geometry_revision() : preview.geometry_revision());
    if (FAILED(target_hr)) { respond_error(connection,target_hr); return; }
    if (split) {
        HRESULT hr = !split->running() ? VFW_E_NOT_CONNECTED :
            command.expected_session && split->session_id() != command.expected_session ? HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH) : S_OK;
        const auto session = split->session_id();
        VideoFrame frame{};
        if (SUCCEEDED(hr)) hr = split->get_frame(session, command.max_age_ms, command.wait_for_new ? command.after_sequence : 0, frame);
        if (command.wait_for_new && (hr == E_PENDING || hr == HRESULT_FROM_WIN32(ERROR_NO_DATA) || hr == HRESULT_FROM_WIN32(ERROR_TIMEOUT))) {
            if (GetTickCount64() < connection.frame_deadline) connection.state = State::WaitingFrame;
            else respond_error(connection, HRESULT_FROM_WIN32(ERROR_TIMEOUT));
            return;
        }
        if (SUCCEEDED(hr)) hr=prepare_target_frame(connection,frame,true,session,split->geometry_revision());
        if (SUCCEEDED(hr)) hr = connection.worker.start(std::move(frame), command.format, session, L"TYcapture-AI:split");
        if (FAILED(hr)) respond_error(connection, hr);
        else { connection.pending_format = command.format; connection.state = State::Processing; }
        return;
    }
    HRESULT hr = !preview.running() ? VFW_E_NOT_CONNECTED :
        command.expected_session && preview.session_id() != command.expected_session ? HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH) : S_OK;
    const auto session = preview.session_id();
    const auto device = preview.device_id();
    VideoFrame frame{};
    if (SUCCEEDED(hr)) hr = preview.get_frame(frame, command.max_age_ms, command.wait_for_new ? command.after_sequence : 0);
    if (command.wait_for_new && (hr == E_PENDING || hr == HRESULT_FROM_WIN32(ERROR_NO_DATA) || hr == HRESULT_FROM_WIN32(ERROR_TIMEOUT))) {
        if (GetTickCount64() < connection.frame_deadline) connection.state = State::WaitingFrame;
        else respond_error(connection, HRESULT_FROM_WIN32(ERROR_TIMEOUT));
        return;
    }
    if (SUCCEEDED(hr) && (!preview.running() || preview.session_id() != session)) hr = HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);
    if (SUCCEEDED(hr)) hr=prepare_target_frame(connection,frame,false,session,preview.geometry_revision());
    if (SUCCEEDED(hr)) hr = connection.worker.start(std::move(frame), command.format, session, device);
    if (FAILED(hr)) respond_error(connection, hr);
    else { connection.pending_format = command.format; connection.state = State::Processing; }
}

void PipeServer::respond(Connection& connection, Preview& preview, HWND parent, SplitCapture* split) {
    AgentCommand command{};
    AgentResponse response{};
    const bool parsed = parse_agent_command(connection.request, command);
    if (split && parsed && command.kind != AgentCommandKind::Frame &&
        command.kind != AgentCommandKind::Status && command.kind != AgentCommandKind::Split && command.kind != AgentCommandKind::Target) {
        respond_error(connection, VFW_E_WRONG_STATE);
        return;
    }
    if (parsed && command.kind == AgentCommandKind::Target) {
        const bool running=split ? split->running() : preview.running();
        const auto session=split ? split->session_id() : preview.session_id();
        if (!running) { respond_error(connection,VFW_E_NOT_CONNECTED); return; }
        if (session != command.expected_session) { respond_error(connection,HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH)); return; }
        // An earlier connection in this tick may have changed a geometry control.
        if (target_) target_->synchronize(split != nullptr,session,split ? split->geometry_revision() : preview.geometry_revision());
        const FocusTargetSnapshot empty{};
        const auto& t=target_ ? target_->snapshot() : empty;
        std::ostringstream json;
        json << "{\"active\":" << (t.active ? "true" : "false")
             << ",\"state\":\"" << (t.active ? "fixed_roi" : t.reason.empty() || t.reason == "cleared" ? "none" : "invalidated")
             << "\",\"reason\":\"" << t.reason << "\",\"mode\":\"" << (split ? "split" : "single")
             << "\",\"target_revision\":" << t.target_revision << ",\"view_revision\":" << t.view_revision;
        if (t.active) {
            std::string source;
            const HRESULT identity_hr=encode_identity(t.source_id,source);
            if (FAILED(identity_hr)) { respond_error(connection,identity_hr); return; }
            json << ",\"selection_sequence\":" << t.selection_sequence
                 << ",\"selection_received_utc_filetime\":" << t.selection_received_utc
                 << ",\"frame_width\":" << t.frame_width << ",\"frame_height\":" << t.frame_height
                 << ",\"x\":" << t.roi.left << ",\"y\":" << t.roi.top
                 << ",\"width\":" << t.roi.right-t.roi.left << ",\"height\":" << t.roi.bottom-t.roi.top
                 << ",\"slot\":" << t.slot << ",\"source_id_utf8_base64\":\"" << source
                 << "\",\"zoom_percent\":" << t.zoom_percent << ",\"mirror\":" << (t.mirror ? "true" : "false")
                 << ",\"focus_x\":" << t.focus_x << ",\"focus_y\":" << t.focus_y;
        }
        json << '}';
        const auto body=json.str(); connection.image.assign(body.begin(),body.end());
        connection.header="OK TARGET session="+std::to_string(session)+" length="+std::to_string(body.size())+"\n";
        connection.offset=0; connection.state=State::Writing;
        return;
    }
    if (parsed && command.kind == AgentCommandKind::Split) {
        if (!split) { respond_error(connection, VFW_E_WRONG_STATE); return; }
        std::vector<VideoDevice> catalog;
        try { catalog = enumerate_video_devices(); }
        catch (...) { respond_error(connection, E_FAIL); return; }
        std::ostringstream json;
        json << '[';
        bool first = true;
        for (unsigned int slot = 0; slot < split->slots(); ++slot) {
            SplitSlotStatus status{};
            if (!split->slot_status(slot, status)) continue;
            std::string id, name;
            const HRESULT id_hr = encode_identity(status.device_id, id);
            if (FAILED(id_hr)) { respond_error(connection, id_hr); return; }
            std::wstring device_name;
            for (const auto& item : catalog) if (item.id == status.device_id) { device_name = item.name; break; }
            const HRESULT name_hr = encode_identity(device_name, name);
            if (FAILED(name_hr)) { respond_error(connection, name_hr); return; }
            if (!first) json << ',';
            first = false;
            json << "{\"slot\":" << slot << ",\"id_utf8_base64\":\"" << id
                 << "\",\"name_utf8_base64\":\"" << name
                 << "\",\"zoom_percent\":" << status.zoom_percent
                 << ",\"mirror\":" << (status.mirror ? 1 : 0)
                 << ",\"driver_zoom\":" << (status.driver_zoom ? 1 : 0)
                 << ",\"driver_zoom_value\":" << status.driver_zoom_value << '}';
        }
        json << ']';
        const auto body = json.str();
        connection.image.assign(body.begin(), body.end());
        std::ostringstream text;
        text << "OK SPLIT session=" << split->session_id() << " slots=" << split->slots()
             << " length=" << connection.image.size() << '\n';
        connection.header = text.str();
        connection.offset = 0;
        connection.state = State::Writing;
        return;
    }
    if (parsed && command.kind == AgentCommandKind::Frame) {
        connection.pending_frame = command;
        connection.frame_deadline = GetTickCount64() + command.wait_ms;
        start_frame(connection, preview, split);
        return;
    }
    HRESULT hr = parsed ? execute_agent_command(preview, command, response, parent) : E_INVALIDARG;
    std::string device;
    if (SUCCEEDED(hr) && (command.kind == AgentCommandKind::Device || command.kind == AgentCommandKind::Start || command.kind == AgentCommandKind::Frame || command.kind == AgentCommandKind::Formats || command.kind == AgentCommandKind::CurrentFormat || command.kind == AgentCommandKind::SetFormat || command.kind == AgentCommandKind::ListControls || (command.expected_session && (command.kind == AgentCommandKind::GetControl || command.kind == AgentCommandKind::SetControl)))) hr = encode_identity(response.device_id, device);
    std::ostringstream text;
    if (FAILED(hr)) {
        text << "ERR 0x" << std::hex << std::uppercase << std::setfill('0') << std::setw(8) << static_cast<unsigned long>(hr) << '\n';
    } else if (command.kind == AgentCommandKind::Status) {
        if (split) text << "OK STATUS running=" << (split->running() ? 1 : 0) << " split=1 slots=" << split->slots()
                       << " session=" << split->session_id() << '\n';
        else text << "OK STATUS running=" << (response.running ? 1 : 0) << '\n';
    } else if (command.kind == AgentCommandKind::Stop) {
        text << "OK STATUS running=" << (response.running ? 1 : 0) << '\n';
    } else if (command.kind == AgentCommandKind::Fault) {
        text << format_agent_fault(response.has_fault, response.fault);
    } else if (command.kind == AgentCommandKind::Devices) {
        std::ostringstream json;
        json << '[';
        bool first = true;
        for (const auto& item : response.devices) {
            std::string id, name;
            hr = encode_identity(item.id, id);
            if (SUCCEEDED(hr)) hr = encode_identity(item.name, name);
            if (FAILED(hr)) break;
            if (!first) json << ',';
            first = false;
            json << "{\"id_utf8_base64\":\"" << id << "\",\"name_utf8_base64\":\"" << name << "\"}";
        }
        json << ']';
        if (FAILED(hr)) {
            text << "ERR 0x" << std::hex << std::uppercase << std::setfill('0') << std::setw(8) << static_cast<unsigned long>(hr) << '\n';
        } else {
            const auto body = json.str();
            connection.image.assign(body.begin(), body.end());
            text << "OK DEVICES count=" << response.devices.size() << " length=" << connection.image.size() << '\n';
        }
    } else if (command.kind == AgentCommandKind::ListControls) {
        std::ostringstream json;
        json << '[';
        bool first = true;
        for (const auto& item : response.controls) {
            if (!first) json << ',';
            first = false;
            json << "{\"name\":\"" << item.definition.name << "\",\"kind\":\""
                 << (item.definition.kind == ControlKind::Camera ? "camera" : "video") << "\",\"hr\":\"0x"
                 << std::hex << std::uppercase << std::setfill('0') << std::setw(8) << static_cast<unsigned long>(item.hr) << std::dec << '"';
            if (SUCCEEDED(item.hr)) {
                const auto& c = item.control;
                json << ",\"value\":" << c.value << ",\"min\":" << c.minimum << ",\"max\":" << c.maximum
                     << ",\"step\":" << c.step << ",\"default\":" << c.default_value << ",\"capabilities\":" << c.capabilities << ",\"flags\":" << c.flags;
            }
            json << '}';
        }
        json << ']';
        const auto body = json.str();
        connection.image.assign(body.begin(), body.end());
        text << "OK CONTROLS session=" << response.session_id << " id_utf8_base64=" << device
             << " count=" << response.controls.size() << " length=" << connection.image.size() << '\n';
    } else if (command.kind == AgentCommandKind::Device || command.kind == AgentCommandKind::Start) {
        text << "OK DEVICE session=" << response.session_id << " id_utf8_base64=" << device << '\n';
    } else if (command.kind == AgentCommandKind::CurrentFormat || command.kind == AgentCommandKind::SetFormat) {
        const auto& item = response.stream_format;
        wchar_t guid[40]{};
        if (!StringFromGUID2(item.subtype, guid, 40)) {
            text << "ERR 0x8000FFFF\n";
        } else {
            text << "OK FORMAT category=" << (command.category == PIN_CATEGORY_CAPTURE ? "CAPTURE" : "PREVIEW")
                 << " session=" << response.session_id << " id_utf8_base64=" << device << " subtype=";
            for (const wchar_t* c = guid; *c; ++c) text << static_cast<char>(*c);
            text << " width=" << item.width << " height=" << item.height
                 << " frame_interval_100ns=" << item.frame_interval_100ns << '\n';
        }
    } else if (command.kind == AgentCommandKind::Formats) {
        std::ostringstream json;
        json << '[';
        bool first = true;
        for (const auto& item : response.formats) {
            wchar_t guid[40]{};
            if (!StringFromGUID2(item.subtype, guid, 40)) { hr = E_UNEXPECTED; break; }
            if (!first) json << ',';
            first = false;
            json << "{\"index\":" << item.index << ",\"subtype\":\"";
            for (const wchar_t* c = guid; *c; ++c) json << static_cast<char>(*c);
            json << "\",\"width\":" << item.width << ",\"height\":" << item.height
                 << ",\"frame_interval_100ns\":" << item.frame_interval_100ns << '}';
        }
        json << ']';
        if (FAILED(hr)) {
            text << "ERR 0x" << std::hex << std::uppercase << std::setfill('0') << std::setw(8) << static_cast<unsigned long>(hr) << '\n';
        } else {
            const auto body = json.str();
            connection.image.assign(body.begin(), body.end());
            text << "OK FORMATS category=" << (command.category == PIN_CATEGORY_CAPTURE ? "CAPTURE" : "PREVIEW")
                 << " session=" << response.session_id << " id_utf8_base64=" << device
                 << " count=" << response.formats.size() << " length=" << connection.image.size() << '\n';
        }
    } else {
        const auto& c = response.control;
        text << "OK CONTROL value=" << c.value << " min=" << c.minimum << " max=" << c.maximum
             << " step=" << c.step << " default=" << c.default_value << " capabilities=" << c.capabilities << " flags=" << c.flags;
        if (command.expected_session) text << " session=" << response.session_id << " id_utf8_base64=" << device;
        text << '\n';
    }
    connection.header = text.str();
    connection.offset = 0;
    connection.state = State::Writing;
}

void PipeServer::tick(Preview& preview, HWND parent, SplitCapture* split, FocusTarget* target) {
    target_=target;
    if (target_) target_->synchronize(split != nullptr,split ? split->session_id() : preview.session_id(),
                                      split ? split->geometry_revision() : preview.geometry_revision());
    if (connections_.empty()) return;
    const auto now = GetTickCount64();
    for (auto& item : connections_) {
        Connection& connection = *item;
        if (connection.pipe == INVALID_HANDLE_VALUE) continue;
        if (connection.state != State::Processing) {
            AgentFrameResult discarded{};
            connection.worker.poll(discarded);
        }
        if (connection.state == State::Listening) {
            if (ConnectNamedPipe(connection.pipe, nullptr) || GetLastError() == ERROR_PIPE_CONNECTED) {
                connection.state = State::Reading;
                connection.activity = now;
                connection.cycle_deadline = now + options_.cycle_timeout_ms;
            }
            continue;
        }
        // Both limits are per connection: a stalled client is dropped without
        // affecting the other clients that are still being served.
        if (now - connection.activity > options_.idle_timeout_ms) {
            note("reset", "idle_timeout");
            reset(connection);
            continue;
        }
        if (now > connection.cycle_deadline) {
            note("reset", "cycle_timeout");
            reset(connection);
            continue;
        }
        if (connection.state == State::WaitingFrame) {
            DWORD available = 0;
            if (!PeekNamedPipe(connection.pipe, nullptr, 0, nullptr, &available, nullptr)) { reset(connection); continue; }
            if (split) {
                if (!split->running() || split->session_id() != connection.pending_frame.expected_session) start_frame(connection, preview, split);
                else if (now >= connection.frame_deadline) respond_error(connection, HRESULT_FROM_WIN32(ERROR_TIMEOUT));
                else start_frame(connection, preview, split);
            } else if (!preview.running() || preview.session_id() != connection.pending_frame.expected_session) start_frame(connection, preview, nullptr);
            else if (now >= connection.frame_deadline) respond_error(connection, HRESULT_FROM_WIN32(ERROR_TIMEOUT));
            else start_frame(connection, preview, nullptr);
            continue;
        }
        if (connection.state == State::Processing) {
            DWORD available = 0;
            if (!PeekNamedPipe(connection.pipe, nullptr, 0, nullptr, &available, nullptr)) { note("peer_gone", "processing"); reset(connection); continue; }
            AgentFrameResult result{};
            if (connection.worker.poll(result)) {
                if (split) finish_split_frame(connection, *split, std::move(result));
                else finish_frame(connection, preview, std::move(result));
            }
            continue;
        }
        if (connection.state == State::Reading || connection.state == State::AwaitingAck) {
            DWORD available = 0;
            if (!PeekNamedPipe(connection.pipe, nullptr, 0, nullptr, &available, nullptr)) { reset(connection); continue; }
            if (!available) continue;
            char data[1024];
            DWORD count = 0;
            if (!ReadFile(connection.pipe, data, (std::min)(available, static_cast<DWORD>(sizeof(data))), &count, nullptr)) { reset(connection); continue; }
            connection.activity = now;
            for (DWORD i = 0; i < count; ++i) {
                if (data[i] == '\n') {
                    if (connection.state == State::AwaitingAck) { reset(connection); break; }
                    connection.state = State::Processing;
                    respond(connection, preview, parent, split);
                    break;
                }
                if (connection.request.size() >= kRequestLimit) { reset(connection); break; }
                connection.request += data[i];
            }
            continue;
        }
        // Recheck immediately before the first response byte, including delayed writes.
        if (!connection.offset && connection.pending_frame.target_frame && connection.header.rfind("OK FRAME ",0)==0) {
            const HRESULT hr=check_target(connection,split != nullptr,split ? split->session_id() : preview.session_id(),
                                           split ? split->geometry_revision() : preview.geometry_revision());
            if (FAILED(hr)) { respond_error(connection,hr); continue; }
        }
        const size_t total = connection.header.size() + connection.image.size();
        const size_t remaining = connection.offset < connection.header.size()
            ? connection.header.size() - connection.offset
            : total - connection.offset;
        if (remaining) {
            const unsigned char* data = connection.offset < connection.header.size()
                ? reinterpret_cast<const unsigned char*>(connection.header.data() + connection.offset)
                : connection.image.data() + (connection.offset - connection.header.size());
            const DWORD chunk = static_cast<DWORD>((std::min)(remaining, kChunkLimit));
            DWORD written = 0;
            if (!WriteFile(connection.pipe, data, chunk, &written, nullptr)) { note("write_failed", ""); reset(connection); continue; }
            if (!written) { note("write_stalled", ""); reset(connection); continue; }
            if (written) { connection.offset += written; connection.activity = now; }
        }
        if (connection.offset == total) { connection.state = State::AwaitingAck; connection.request.clear(); }
    }
}

}
