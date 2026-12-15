#include "online_update.h"
#include "version.h"

#include <bcrypt.h>
#include <objbase.h>
#include <shellapi.h>
#include <winhttp.h>
#include <charconv>
#include <thread>
#include <utility>

namespace tycapture {
namespace {
constexpr wchar_t host[] = L"github.com";
constexpr wchar_t releases[] = L"/hoursjl/TYCapture-AI/releases/";
constexpr std::uint64_t max_installer = 256ULL * 1024 * 1024;
using Version = std::array<unsigned int, 3>;

bool parse_version(std::string_view value, Version& version) {
    for (size_t i = 0; i < version.size(); ++i) {
        const auto dot = value.find('.');
        const auto part = value.substr(0, dot);
        if (part.empty() || part.size() > 5 || (part.size() > 1 && part.front() == '0')) return false;
        const auto parsed = std::from_chars(part.data(), part.data() + part.size(), version[i]);
        if (parsed.ec != std::errc{} || parsed.ptr != part.data() + part.size() || version[i] > 65535) return false;
        if (i == version.size() - 1) return dot == std::string_view::npos;
        if (dot == std::string_view::npos) return false;
        value.remove_prefix(dot + 1);
    }
    return false;
}

int hex_value(char value) {
    if (value >= '0' && value <= '9') return value - '0';
    if (value >= 'a' && value <= 'f') return value - 'a' + 10;
    if (value >= 'A' && value <= 'F') return value - 'A' + 10;
    return -1;
}

std::string_view next_line(std::string_view& text) {
    const auto end = text.find('\n');
    auto line = text.substr(0, end);
    text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);
    if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
    return line;
}

HRESULT system_error() {
    const DWORD error = GetLastError();
    return error == ERROR_SUCCESS ? E_FAIL : HRESULT_FROM_WIN32(error);
}

struct HttpHandle {
    HINTERNET value;
    ~HttpHandle() { if (value) WinHttpCloseHandle(value); }
};

struct FileHandle {
    HANDLE value;
    ~FileHandle() { if (value != INVALID_HANDLE_VALUE) CloseHandle(value); }
};

struct Sha256 {
    BCRYPT_ALG_HANDLE algorithm = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    ~Sha256() {
        if (hash) BCryptDestroyHash(hash);
        if (algorithm) BCryptCloseAlgorithmProvider(algorithm, 0);
    }
    bool open() {
        return BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0) == 0 &&
               BCryptCreateHash(algorithm, &hash, nullptr, 0, nullptr, 0, 0) == 0;
    }
};

template<class Sink>
HRESULT get_release_asset(const std::wstring& path, DWORD budget_ms, Sink sink) {
    const ULONGLONG started = GetTickCount64();
    const HttpHandle session{WinHttpOpen(L"TYcapture-AI/" TYCAPTURE_VERSION_W,
        WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0)};
    if (!session.value || !WinHttpSetTimeouts(session.value, 8000, 8000, 8000, 8000)) return system_error();
    const HttpHandle connection{WinHttpConnect(session.value, host, INTERNET_DEFAULT_HTTPS_PORT, 0)};
    if (!connection.value) return system_error();
    const HttpHandle request{WinHttpOpenRequest(connection.value, L"GET", path.c_str(), nullptr,
        WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE | WINHTTP_FLAG_REFRESH)};
    if (!request.value) return system_error();
    DWORD redirects = WINHTTP_OPTION_REDIRECT_POLICY_DISALLOW_HTTPS_TO_HTTP;
    if (!WinHttpSetOption(request.value, WINHTTP_OPTION_REDIRECT_POLICY, &redirects, sizeof(redirects)) ||
        !WinHttpSendRequest(request.value, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
        !WinHttpReceiveResponse(request.value, nullptr)) return system_error();
    DWORD status = 0, status_size = sizeof(status);
    if (!WinHttpQueryHeaders(request.value, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
        WINHTTP_HEADER_NAME_BY_INDEX, &status, &status_size, WINHTTP_NO_HEADER_INDEX)) return system_error();
    if (status == 404) return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
    if (status != 200) return HRESULT_FROM_WIN32(ERROR_WINHTTP_INVALID_SERVER_RESPONSE);

    std::array<unsigned char, 64 * 1024> buffer;
    do {
        DWORD read = 0;
        if (!WinHttpReadData(request.value, buffer.data(), static_cast<DWORD>(buffer.size()), &read)) return system_error();
        if (!read) return S_OK;
        const HRESULT hr = sink(buffer.data(), read);
        if (FAILED(hr)) return hr;
    } while (GetTickCount64() - started < budget_ms);
    return HRESULT_FROM_WIN32(ERROR_TIMEOUT);
}

HRESULT fetch_manifest(UpdateTask& task) {
    std::string body;
    const HRESULT hr = get_release_asset(std::wstring(releases) + L"latest/download/update-windows-x64.txt", 20000,
        [&](const unsigned char* data, DWORD size) {
            if (body.size() + size > 256) return HRESULT_FROM_WIN32(ERROR_INVALID_DATA);
            body.append(reinterpret_cast<const char*>(data), size);
            return S_OK;
        });
    if (FAILED(hr)) return hr;
    if (!parse_release_update(body, task.release)) return HRESULT_FROM_WIN32(ERROR_INVALID_DATA);
    return release_is_newer(task.release.version, TYCAPTURE_VERSION) ? S_OK : S_FALSE;
}

HRESULT fetch_installer(UpdateTask& task) {
    GUID guid{};
    wchar_t random_name[40]{};
    wchar_t temp[MAX_PATH + 1]{};
    const DWORD length = GetTempPathW(static_cast<DWORD>(std::size(temp)), temp);
    if (!length || length >= std::size(temp)) return HRESULT_FROM_WIN32(ERROR_BUFFER_OVERFLOW);
    if (FAILED(CoCreateGuid(&guid)) || !StringFromGUID2(guid, random_name, static_cast<int>(std::size(random_name)))) return E_FAIL;
    const std::wstring version(task.release.version.begin(), task.release.version.end());
    const std::wstring path = std::wstring(temp, length) + L"TYcapture-AI-Setup-" + version + L"-" + random_name + L".exe";
    const FileHandle file{CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr)};
    if (file.value == INVALID_HANDLE_VALUE) return system_error();
    task.installer = path;
    Sha256 sha;
    if (!sha.open()) return E_FAIL;

    std::uint64_t total = 0;
    const auto url = std::wstring(releases) + L"download/v" + version + L"/TYcapture-AI-Setup-" + version + L"-x64.exe";
    HRESULT hr = get_release_asset(url, 300000, [&](unsigned char* data, DWORD size) {
        if (total + size > task.release.size) return HRESULT_FROM_WIN32(ERROR_INVALID_DATA);
        if (BCryptHashData(sha.hash, data, size, 0) != 0) return E_FAIL;
        DWORD written = 0;
        if (!WriteFile(file.value, data, size, &written, nullptr)) return system_error();
        if (written != size) return HRESULT_FROM_WIN32(ERROR_WRITE_FAULT);
        total += size;
        task.percent.store(static_cast<unsigned int>(total * 100 / task.release.size), std::memory_order_relaxed);
        return S_OK;
    });
    if (FAILED(hr)) return hr;
    decltype(task.release.sha256) actual{};
    if (total != task.release.size || BCryptFinishHash(sha.hash, actual.data(), static_cast<ULONG>(actual.size()), 0) != 0 ||
        actual != task.release.sha256) return HRESULT_FROM_WIN32(ERROR_INVALID_DATA);
    if (!FlushFileBuffers(file.value)) return system_error();

    // Apply Internet-zone metadata on filesystems that support it.
    const auto stream = path + L":Zone.Identifier";
    const FileHandle zone{CreateFileW(stream.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr)};
    if (zone.value != INVALID_HANDLE_VALUE) {
        constexpr char mark[] = "[ZoneTransfer]\r\nZoneId=3\r\n";
        DWORD written = 0;
        WriteFile(zone.value, mark, sizeof(mark) - 1, &written, nullptr);
    }
    return S_OK;
}

std::shared_ptr<UpdateTask> start_task(ReleaseUpdate release, HRESULT (*run)(UpdateTask&)) {
    try {
        auto task = std::make_shared<UpdateTask>();
        task->release = std::move(release);
        std::thread([task, run] {
            try { task->result = run(*task); }
            catch (...) { task->result = E_FAIL; }
            task->completed.store(true, std::memory_order_release);
        }).detach();
        return task;
    } catch (...) {
        return {};
    }
}
}

bool parse_release_update(std::string_view manifest, ReleaseUpdate& release) {
    ReleaseUpdate parsed;
    Version version{};
    const auto name = next_line(manifest);
    const auto digest = next_line(manifest);
    const auto size = next_line(manifest);
    if (!manifest.empty() || !parse_version(name, version) || digest.size() != parsed.sha256.size() * 2 || size.empty()) return false;
    const auto length = std::from_chars(size.data(), size.data() + size.size(), parsed.size);
    if (length.ec != std::errc{} || length.ptr != size.data() + size.size() || !parsed.size || parsed.size > max_installer) return false;
    for (size_t i = 0; i < parsed.sha256.size(); ++i) {
        const int high = hex_value(digest[2 * i]);
        const int low = hex_value(digest[2 * i + 1]);
        if (high < 0 || low < 0) return false;
        parsed.sha256[i] = static_cast<unsigned char>(high * 16 + low);
    }
    parsed.version = name;
    release = std::move(parsed);
    return true;
}

bool release_is_newer(std::string_view candidate, std::string_view current) {
    Version candidate_parts{}, current_parts{};
    return parse_version(candidate, candidate_parts) && parse_version(current, current_parts) && candidate_parts > current_parts;
}

UpdateTask::~UpdateTask() {
    if (!installer.empty()) DeleteFileW(installer.c_str());
}

std::shared_ptr<UpdateTask> check_for_update() { return start_task({}, fetch_manifest); }

std::shared_ptr<UpdateTask> download_update(ReleaseUpdate release) { return start_task(std::move(release), fetch_installer); }

std::wstring update_install_parameters(std::wstring_view running_exe) {
    const auto slash = running_exe.find_last_of(L"\\/");
    constexpr std::wstring_view installed_name = L"TYcapture-AI.exe";
    if (slash == std::wstring_view::npos || slash < 2) return {};
    const auto name = running_exe.substr(slash + 1);
    if (name.size() != installed_name.size() || CompareStringOrdinal(name.data(), static_cast<int>(name.size()),
        installed_name.data(), static_cast<int>(installed_name.size()), TRUE) != CSTR_EQUAL) return {};
    // The installed executable has a stable name. Versioned portable copies use the setup default.
    const auto directory = running_exe.substr(0, slash);
    if (slash == 2 && directory[1] == L':') return L"/DIR=" + std::wstring(running_exe.substr(0, slash + 1));
    return L"/DIR=\"" + std::wstring(directory) + L"\"";
}

bool launch_update(UpdateTask& task) {
    if (task.result != S_OK || task.installer.empty()) return false;
    std::wstring executable(32768, L'\0');
    const DWORD length = GetModuleFileNameW(nullptr, executable.data(), static_cast<DWORD>(executable.size()));
    const auto arguments = length && length < executable.size() ? update_install_parameters({executable.data(), length}) : std::wstring();
    // After ShellExecute succeeds, Windows or the installer owns the opened file.
    const auto result = reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"open", task.installer.c_str(),
                                                               arguments.empty() ? nullptr : arguments.c_str(), nullptr, SW_SHOWNORMAL));
    if (result <= 32) return false;
    task.installer.clear();
    return true;
}

}
