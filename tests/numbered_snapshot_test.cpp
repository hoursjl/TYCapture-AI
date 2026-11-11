#include "numbered_snapshot.h"
#include <cassert>
#include <cstring>
#include <string>

int wmain() {
    assert(SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)));
    wchar_t temp[MAX_PATH]{};
    assert(GetTempPathW(MAX_PATH, temp));
    std::wstring directory = std::wstring(temp) + L"TYcapture-snapshot-test-" + std::to_wstring(GetCurrentProcessId());
    assert(CreateDirectoryW(directory.c_str(), nullptr));
    std::wstring base = directory + L"\\image.png", first, second;
    const std::wstring existing = directory + L"\\image_000001.png";
    HANDLE original = CreateFileW(existing.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    assert(original != INVALID_HANDLE_VALUE);
    DWORD count = 0;
    assert(WriteFile(original, "keep", 4, &count, nullptr) && count == 4 && CloseHandle(original));
    tycapture::VideoFrame frame{};
    frame.width = 1; frame.height = 1; frame.stride = 4; frame.pixels = {1, 2, 3, 0};
    assert(SUCCEEDED(tycapture::save_numbered_snapshot(frame, tycapture::ImageFormat::Png, base, first)));
    assert(SUCCEEDED(tycapture::save_numbered_snapshot(frame, tycapture::ImageFormat::Png, base, second)));
    assert(first != second && first != existing && second != existing);
    original = CreateFileW(existing.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    char old[4]{};
    assert(original != INVALID_HANDLE_VALUE && ReadFile(original, old, 4, &count, nullptr) && count == 4 && std::memcmp(old, "keep", 4) == 0 && CloseHandle(original));
    HANDLE image = CreateFileW(first.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    unsigned char signature[8]{};
    const unsigned char expected[] = {137, 80, 78, 71, 13, 10, 26, 10};
    assert(image != INVALID_HANDLE_VALUE && ReadFile(image, signature, 8, &count, nullptr) && count == 8 && std::memcmp(signature, expected, 8) == 0 && CloseHandle(image));
    frame.pixels.clear();
    std::wstring failed = L"unexpected";
    assert(FAILED(tycapture::save_numbered_snapshot(frame, tycapture::ImageFormat::Png, base, failed)) && failed.empty());
    assert(DeleteFileW(first.c_str()) && DeleteFileW(second.c_str()) && DeleteFileW(existing.c_str()) && RemoveDirectoryW(directory.c_str()));
    CoUninitialize();
}
