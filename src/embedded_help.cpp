#include "embedded_help.h"
#include "resource.h"
#include "version.h"
#include <shlobj.h>
#include <cstring>
#include <new>

namespace tycapture {
namespace {

struct FileHandle {
    HANDLE value = INVALID_HANDLE_VALUE;
    ~FileHandle() { if (value != INVALID_HANDLE_VALUE) CloseHandle(value); }
    void close() { if (value != INVALID_HANDLE_VALUE) { CloseHandle(value); value = INVALID_HANDLE_VALUE; } }
};

struct TemporaryFile {
    std::wstring path;
    FileHandle file;
    ~TemporaryFile() { file.close(); if (!path.empty()) DeleteFileW(path.c_str()); }
};

struct HelpResource {
    int id;
    const wchar_t* name;
    const void* data = nullptr;
    DWORD size = 0;
};

HRESULT win32_failure() {
    const DWORD error = GetLastError();
    return HRESULT_FROM_WIN32(error ? error : ERROR_GEN_FAILURE);
}

HRESULT ensure_directory(const std::wstring& path) {
    if (CreateDirectoryW(path.c_str(), nullptr)) return S_OK;
    const DWORD error = GetLastError();
    if (error != ERROR_ALREADY_EXISTS) return HRESULT_FROM_WIN32(error);
    const DWORD attributes = GetFileAttributesW(path.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES) return win32_failure();
    return attributes & FILE_ATTRIBUTE_DIRECTORY ? S_OK : HRESULT_FROM_WIN32(ERROR_DIRECTORY);
}

HRESULT file_matches(const std::wstring& path, const HelpResource& resource, bool& matches) {
    matches = false;
    FileHandle file;
    file.value = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE,
                             nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file.value == INVALID_HANDLE_VALUE) {
        const DWORD error = GetLastError();
        return error == ERROR_FILE_NOT_FOUND ? S_OK : HRESULT_FROM_WIN32(error);
    }
    LARGE_INTEGER size{};
    if (!GetFileSizeEx(file.value, &size)) return win32_failure();
    if (size.QuadPart != resource.size) return S_OK;
    BYTE buffer[65536];
    DWORD offset = 0;
    while (offset < resource.size) {
        const DWORD remaining = resource.size - offset;
        const DWORD requested = remaining < sizeof(buffer) ? remaining : static_cast<DWORD>(sizeof(buffer));
        DWORD read = 0;
        if (!ReadFile(file.value, buffer, requested, &read, nullptr)) return win32_failure();
        if (read != requested) return HRESULT_FROM_WIN32(ERROR_HANDLE_EOF);
        if (std::memcmp(buffer, static_cast<const BYTE*>(resource.data) + offset, read) != 0) return S_OK;
        offset += read;
    }
    matches = true;
    return S_OK;
}

HRESULT export_resource(const std::wstring& path, const HelpResource& resource) {
    bool matches = false;
    HRESULT hr = file_matches(path, resource, matches);
    if (FAILED(hr) || matches) return hr;

    // Write beside the target so replacement stays on the same volume.
    TemporaryFile temporary;
    static volatile LONG sequence = 0;
    for (int attempt = 0; attempt < 32; ++attempt) {
        temporary.path = path + L".tmp." + std::to_wstring(GetCurrentProcessId()) + L"." +
                         std::to_wstring(GetTickCount64()) + L"." +
                         std::to_wstring(static_cast<ULONG>(InterlockedIncrement(&sequence)));
        temporary.file.value = CreateFileW(temporary.path.c_str(), GENERIC_WRITE, 0, nullptr,
                                           CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (temporary.file.value != INVALID_HANDLE_VALUE) break;
        const DWORD error = GetLastError();
        // Never remove another call's temporary file after a name collision.
        temporary.path.clear();
        if (error != ERROR_FILE_EXISTS && error != ERROR_ALREADY_EXISTS) return HRESULT_FROM_WIN32(error);
    }
    if (temporary.file.value == INVALID_HANDLE_VALUE) return HRESULT_FROM_WIN32(ERROR_FILE_EXISTS);
    DWORD written = 0;
    if (!WriteFile(temporary.file.value, resource.data, resource.size, &written, nullptr)) return win32_failure();
    if (written != resource.size) return HRESULT_FROM_WIN32(ERROR_WRITE_FAULT);
    LARGE_INTEGER size{};
    if (!GetFileSizeEx(temporary.file.value, &size)) return win32_failure();
    if (size.QuadPart != resource.size) return HRESULT_FROM_WIN32(ERROR_WRITE_FAULT);
    if (!FlushFileBuffers(temporary.file.value)) return win32_failure();
    temporary.file.close();
    if (!MoveFileExW(temporary.path.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return win32_failure();
    temporary.path.clear();
    return S_OK;
}

}

HRESULT embedded_help_path(bool pdf, std::wstring& path) {
    path.clear();
    try {
        HelpResource resources[] = {
            { IDR_HELP_HTML, L"TYcapture-AI-Help.html" },
            { IDR_HELP_PDF, L"TYcapture-AI-\x4e00\x671f\x7528\x6237\x624b\x518c.pdf" },
            { IDR_HELP_CHANGELOG, L"CHANGELOG.md" },
            { IDR_AI_NOTICES, L"THIRD-PARTY-NOTICES.txt" }
        };
        const HMODULE module = GetModuleHandleW(nullptr);
        if (!module) return win32_failure();
        for (auto& resource : resources) {
            const HRSRC info = FindResourceW(module, MAKEINTRESOURCEW(resource.id), RT_RCDATA);
            if (!info) return win32_failure();
            resource.size = SizeofResource(module, info);
            if (!resource.size) return HRESULT_FROM_WIN32(ERROR_RESOURCE_DATA_NOT_FOUND);
            const HGLOBAL loaded = LoadResource(module, info);
            if (!loaded) return win32_failure();
            resource.data = LockResource(loaded);
            if (!resource.data) return HRESULT_FROM_WIN32(ERROR_RESOURCE_DATA_NOT_FOUND);
        }
        PWSTR local = nullptr;
        const HRESULT folder_hr = SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &local);
        if (FAILED(folder_hr)) { CoTaskMemFree(local); return folder_hr; }
        std::wstring directory;
        try { directory = local; } catch (...) { CoTaskMemFree(local); throw; }
        CoTaskMemFree(local);
        const wchar_t* parts[] = { L"TYcapture-AI", L"Help", TYCAPTURE_VERSION_W };
        for (const auto* part : parts) {
            directory += L"\\";
            directory += part;
            const HRESULT hr = ensure_directory(directory);
            if (FAILED(hr)) return hr;
        }
        for (const auto& resource : resources) {
            const HRESULT hr = export_resource(directory + L"\\" + resource.name, resource);
            if (FAILED(hr)) return hr;
        }
        path = directory + L"\\" + resources[pdf ? 1 : 0].name;
        return S_OK;
    } catch (const std::bad_alloc&) {
        path.clear();
        return E_OUTOFMEMORY;
    }
}

}
