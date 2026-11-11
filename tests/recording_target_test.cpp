#include "recording_target.h"
#include <cassert>
#include <string>

int wmain() {
    const std::wstring name = L"Software\\TYcapture-AI-target-test-" + std::to_wstring(GetCurrentProcessId());
    HKEY key = nullptr; DWORD disposition = 0;
    assert(RegCreateKeyExW(HKEY_CURRENT_USER, name.c_str(), 0, nullptr, 0, KEY_ALL_ACCESS, nullptr, &key, &disposition) == ERROR_SUCCESS);
    assert(disposition == REG_CREATED_NEW_KEY);
    wchar_t temp[MAX_PATH]{}; assert(GetTempPathW(MAX_PATH, temp));
    const std::wstring folder = std::wstring(temp) + L"tycapture-target-" + std::to_wstring(GetCurrentProcessId());
    assert(CreateDirectoryW(folder.c_str(), nullptr));
    const std::wstring base = folder + L"\\video.mp4";
    tycapture::RecordingTarget target{L"unchanged", tycapture::RecordingFormat::Avi};
    assert(tycapture::load_recording_target(key, target) == S_FALSE && target.path == L"unchanged");
    assert(SUCCEEDED(tycapture::save_recording_target(key, {base, tycapture::RecordingFormat::HevcMp4})));
    assert(SUCCEEDED(tycapture::load_recording_target(key, target)) && target.path == base && target.format == tycapture::RecordingFormat::HevcMp4);
    assert(tycapture::save_recording_target(key, {base, tycapture::RecordingFormat::Avi}) == E_INVALIDARG);
    assert(tycapture::save_recording_target(key, {L"relative.mp4", tycapture::RecordingFormat::HevcMp4}) == E_INVALIDARG);
    const std::wstring first = folder + L"\\video_000001.mp4";
    HANDLE file = CreateFileW(first.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    assert(file != INVALID_HANDLE_VALUE);
    const char sentinel[] = "keep"; DWORD written = 0;
    assert(WriteFile(file, sentinel, sizeof(sentinel), &written, nullptr) && written == sizeof(sentinel));
    CloseHandle(file);
    std::wstring next;
    assert(SUCCEEDED(tycapture::next_recording_path(target, next)) && next == folder + L"\\video_000002.mp4");
    file = CreateFileW(first.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    char actual[sizeof(sentinel)]{}; DWORD read = 0;
    assert(file != INVALID_HANDLE_VALUE && ReadFile(file, actual, sizeof(actual), &read, nullptr) && read == sizeof(actual) && memcmp(actual, sentinel, sizeof(actual)) == 0);
    CloseHandle(file);
    assert(DeleteFileW(first.c_str()));
    assert(RemoveDirectoryW(folder.c_str()));
    const BYTE bad[] = {1, 2, 3};
    assert(RegSetValueExW(key, L"RecordingTarget", 0, REG_BINARY, bad, sizeof(bad)) == ERROR_SUCCESS);
    target = {L"unchanged", tycapture::RecordingFormat::Avi};
    assert(FAILED(tycapture::load_recording_target(key, target)) && target.path == L"unchanged");
    RegCloseKey(key);
    assert(RegDeleteKeyW(HKEY_CURRENT_USER, name.c_str()) == ERROR_SUCCESS);
}
