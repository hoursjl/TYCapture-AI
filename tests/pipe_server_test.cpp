#include "pipe_server.h"
#include "auto_tune_session.h"
#include <atomic>
#include <cassert>
#include <string>
#include <thread>

namespace {

HANDLE connect_pipe(const std::wstring& name) {
    for (int i = 0; i < 2000; ++i) {
        HANDLE pipe = CreateFileW(name.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        if (pipe != INVALID_HANDLE_VALUE) return pipe;
        Sleep(5);
    }
    return INVALID_HANDLE_VALUE;
}

bool send_request(HANDLE pipe, const char* request) {
    const std::string text = std::string(request) + "\n";
    DWORD written = 0;
    return WriteFile(pipe, text.data(), static_cast<DWORD>(text.size()), &written, nullptr) && written == text.size();
}

bool read_line(HANDLE pipe, std::string& line) {
    char byte = 0;
    DWORD count = 0;
    while (ReadFile(pipe, &byte, 1, &count, nullptr) && count == 1) {
        if (byte == '\n') return true;
        line += byte;
    }
    return false;
}

void send_ack(HANDLE pipe) {
    const char ack[] = "ACK\n";
    DWORD written = 0;
    WriteFile(pipe, ack, sizeof(ack) - 1, &written, nullptr);
}

// One command per connection: send, read the reply line, acknowledge, keep the handle.
std::string request_reply(tycapture::PipeServer& server, tycapture::Preview& preview, HANDLE pipe,
                          const char* request = "STATUS", tycapture::AutoTuneSession* tune = nullptr) {
    if (!send_request(pipe, request)) return std::string();
    std::string reply;
    DWORD available = 0;
    for (int i = 0; i < 2000 && !available; ++i) {
        server.tick(preview, nullptr, nullptr, nullptr, nullptr, nullptr, tune);
        if (!PeekNamedPipe(pipe, nullptr, 0, nullptr, &available, nullptr)) break;
        if (!available) Sleep(5);
    }
    if (!available) return std::string();
    if (!read_line(pipe, reply)) return std::string();
    send_ack(pipe);
    return reply;
}

}

int main() {
    assert(SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)));
    {
        tycapture::Preview preview;
        tycapture::PipeServer::Options options;
        options.max_connections = 4;
        options.idle_timeout_ms = 2000;
        options.cycle_timeout_ms = 2000;
        tycapture::PipeServer server({}, options);
        const auto name = L"\\\\.\\pipe\\TYcapture-AI-test-" + std::to_wstring(GetCurrentProcessId());
        assert(SUCCEEDED(server.start(name)));
        assert(server.capacity() == 4);

        // The first client keeps its connection open after the reply.
        HANDLE first = connect_pipe(name);
        assert(first != INVALID_HANDLE_VALUE);
        assert(request_reply(server, preview, first) == "OK STATUS running=0");

        // A second client is served while the first one is still connected.
        HANDLE second = connect_pipe(name);
        assert(second != INVALID_HANDLE_VALUE);
        assert(request_reply(server, preview, second) == "OK STATUS running=0");

        // A client that connects but never sends anything must not block the others.
        HANDLE stalled = connect_pipe(name);
        assert(stalled != INVALID_HANDLE_VALUE);
        HANDLE third = connect_pipe(name);
        assert(third != INVALID_HANDLE_VALUE);
        assert(request_reply(server, preview, third) == "OK STATUS running=0");

        // The stalled connection is dropped by the idle timeout and the freed slot
        // accepts a new client again.
        const auto deadline = GetTickCount64() + 5000;
        while (GetTickCount64() < deadline) {
            server.tick(preview);
            Sleep(10);
        }
        HANDLE fourth = connect_pipe(name);
        assert(fourth != INVALID_HANDLE_VALUE);
        assert(request_reply(server, preview, fourth) == "OK STATUS running=0");

        CloseHandle(first);
        CloseHandle(second);
        CloseHandle(stalled);
        CloseHandle(third);
        CloseHandle(fourth);

        // Verify wire replies without starting any capture graph.
        tycapture::SplitCapture split;
        tycapture::FocusTarget focus;
        tycapture::AutoTuneSession tune(preview, split, focus);
        for (const char* command : {"METRICS 1", "AUTOTUNE 1", "AUTOTUNE UNDO 1", "METRICS 0"}) {
            server.tick(preview);
            HANDLE client = connect_pipe(name);
            assert(client != INVALID_HANDLE_VALUE);
            const auto reply = request_reply(server, preview, client, command, &tune);
            assert(reply == (std::string(command) == "METRICS 0" ? "ERR 0x80070057" : "ERR 0x80040209"));
            CloseHandle(client);
        }
        server.stop();
    }
    CoUninitialize();
}