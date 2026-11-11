#include "clipboard_image.h"
#include <cassert>
#include <cstdio>
#include <string>

int wmain(int argc, wchar_t**) {
    if (argc > 1) {
        HWND owner = CreateWindowW(L"STATIC", L"clipboard test", WS_OVERLAPPED, 0, 0, 1, 1, nullptr, nullptr, nullptr, nullptr);
        assert(owner);
        tycapture::VideoFrame frame{};
        frame.width = 1; frame.height = 1; frame.stride = 4; frame.pixels = {12, 34, 56, 0};
        assert(SUCCEEDED(tycapture::copy_frame_to_clipboard(owner, frame)));
        assert(OpenClipboard(owner));
        HGLOBAL memory = GetClipboardData(CF_DIB);
        assert(memory);
        auto* bytes = static_cast<unsigned char*>(GlobalLock(memory));
        assert(bytes);
        auto* header = reinterpret_cast<BITMAPINFOHEADER*>(bytes);
        assert(header->biWidth == 1 && header->biHeight == -1 && header->biBitCount == 24);
        assert(bytes[sizeof(BITMAPINFOHEADER)] == 12 && bytes[sizeof(BITMAPINFOHEADER) + 1] == 34 && bytes[sizeof(BITMAPINFOHEADER) + 2] == 56);
        GlobalUnlock(memory);
        CloseClipboard();
        frame.pixels.clear();
        assert(FAILED(tycapture::copy_frame_to_clipboard(owner, frame)));
        assert(OpenClipboard(owner));
        assert(GetClipboardData(CF_DIB));
        CloseClipboard();
        DestroyWindow(owner);
        return 0;
    }
    const std::wstring name = L"TYcaptureClipboardTest-" + std::to_wstring(GetCurrentProcessId());
    HWINSTA original = GetProcessWindowStation();
    HWINSTA station = CreateWindowStationW(name.c_str(), 0, WINSTA_ALL_ACCESS, nullptr);
    if (!station) { std::printf("SKIP: CreateWindowStation: %lu\n", GetLastError()); return 77; }
    if (!SetProcessWindowStation(station)) { std::printf("SetProcessWindowStation: %lu\n", GetLastError()); return 3; }
    HDESK desktop = CreateDesktopW(L"Test", nullptr, nullptr, 0, GENERIC_ALL, nullptr);
    assert(desktop && SetProcessWindowStation(original));
    wchar_t path[MAX_PATH]{};
    assert(GetModuleFileNameW(nullptr, path, MAX_PATH));
    std::wstring command = L"\"" + std::wstring(path) + L"\" child";
    std::wstring target = name + L"\\Test";
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    startup.lpDesktop = target.data();
    PROCESS_INFORMATION process{};
    assert(CreateProcessW(path, command.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &startup, &process));
    assert(WaitForSingleObject(process.hProcess, 10000) == WAIT_OBJECT_0);
    DWORD code = 1;
    assert(GetExitCodeProcess(process.hProcess, &code));
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    CloseDesktop(desktop);
    CloseWindowStation(station);
    return static_cast<int>(code);
}
