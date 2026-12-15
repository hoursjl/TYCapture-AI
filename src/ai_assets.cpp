#include "ai_assets.h"
#include "resource.h"

#include <wincrypt.h>
#include <shlobj.h>
#include <algorithm>
#include <atomic>
#include <filesystem>
#include <limits>
#include <utility>

namespace {

class Handle {
public:
    explicit Handle(HANDLE value = INVALID_HANDLE_VALUE) : value_(value) {}
    ~Handle() { if (value_ != INVALID_HANDLE_VALUE && value_) CloseHandle(value_); }
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
    HANDLE get() const { return value_; }
private:
    HANDLE value_;
};

HRESULT last_error() {
    const DWORD error = GetLastError();
    return HRESULT_FROM_WIN32(error ? error : ERROR_GEN_FAILURE);
}

HRESULT hash_bytes(AiAssetView bytes, std::string& result) {
    if (!bytes.data || !bytes.size || bytes.size > (std::numeric_limits<DWORD>::max)())
        return E_INVALIDARG;
    BYTE digest[32]{};
    DWORD size = sizeof(digest);
    if (!CryptHashCertificate2(L"SHA256", 0, nullptr, bytes.data,
                              static_cast<DWORD>(bytes.size), digest, &size))
        return last_error();
    const char digits[] = "0123456789abcdef";
    result.clear();
    for (BYTE value : digest) {
        result.push_back(digits[value >> 4]);
        result.push_back(digits[value & 15]);
    }
    return S_OK;
}

bool valid_name(const std::wstring& name) {
    if (name.empty() || name.size() > 128 || name.front() == L'.' ||
        name.back() == L'.' || name.back() == L' ') return false;
    for (wchar_t c : name) {
        if (!((c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') ||
              (c >= L'0' && c <= L'9') || c == L'_' || c == L'-' || c == L'.'))
            return false;
    }
    std::wstring stem = name.substr(0, name.find(L'.'));
    std::transform(stem.begin(), stem.end(), stem.begin(), [](wchar_t c) {
        return static_cast<wchar_t>(c >= L'a' && c <= L'z' ? c - L'a' + L'A' : c);
    });
    if (stem == L"CON" || stem == L"PRN" || stem == L"AUX" || stem == L"NUL")
        return false;
    return !(stem.size() == 4 && (stem.substr(0, 3) == L"COM" || stem.substr(0, 3) == L"LPT") &&
             stem[3] >= L'0' && stem[3] <= L'9');
}

HRESULT validate_files(const std::vector<AiCachedFile>& files) {
    if (files.empty()) return E_INVALIDARG;
    for (size_t i = 0; i < files.size(); ++i) {
        const auto& file = files[i];
        if (!valid_name(file.name) || file.sha256.size() != 64 ||
            file.sha256.find_first_not_of("0123456789abcdef") != std::string::npos)
            return E_INVALIDARG;
        for (size_t j = 0; j < i; ++j)
            if (_wcsicmp(file.name.c_str(), files[j].name.c_str()) == 0) return E_INVALIDARG;
        std::string actual;
        HRESULT hr = hash_bytes(file.bytes, actual);
        if (FAILED(hr)) return hr;
        if (actual != file.sha256) return HRESULT_FROM_WIN32(ERROR_CRC);
    }
    return S_OK;
}

HRESULT verify_file(const std::wstring& path, const AiCachedFile& expected) {
    Handle file(CreateFileW(path.c_str(), GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
    if (file.get() == INVALID_HANDLE_VALUE) return last_error();
    BY_HANDLE_FILE_INFORMATION info{};
    if (!GetFileInformationByHandle(file.get(), &info)) return last_error();
    if (info.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY))
        return HRESULT_FROM_WIN32(ERROR_ACCESS_DENIED);
    LARGE_INTEGER size{};
    if (!GetFileSizeEx(file.get(), &size)) return last_error();
    if (size.QuadPart != static_cast<LONGLONG>(expected.bytes.size))
        return HRESULT_FROM_WIN32(ERROR_CRC);
    Handle mapping(CreateFileMappingW(file.get(), nullptr, PAGE_READONLY, 0, 0, nullptr));
    if (!mapping.get()) return last_error();
    const auto* data = static_cast<const unsigned char*>(MapViewOfFile(mapping.get(), FILE_MAP_READ, 0, 0, 0));
    if (!data) return last_error();
    std::string actual;
    HRESULT hr = hash_bytes({data, expected.bytes.size}, actual);
    UnmapViewOfFile(data);
    if (FAILED(hr)) return hr;
    return actual == expected.sha256 ? S_OK : HRESULT_FROM_WIN32(ERROR_CRC);
}

HRESULT export_file(const std::wstring& path, const AiCachedFile& file) {
    if (SUCCEEDED(verify_file(path, file))) return S_OK;
    static std::atomic<unsigned long long> sequence{0};
    std::wstring temporary;
    HANDLE raw = INVALID_HANDLE_VALUE;
    for (int attempt = 0; attempt < 16; ++attempt) {
        temporary = path + L"." + std::to_wstring(GetCurrentProcessId()) + L"." +
            std::to_wstring(GetCurrentThreadId()) + L"." + std::to_wstring(++sequence) + L".tmp";
        raw = CreateFileW(temporary.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                          FILE_ATTRIBUTE_NORMAL, nullptr);
        if (raw != INVALID_HANDLE_VALUE) break;
        if (GetLastError() != ERROR_FILE_EXISTS && GetLastError() != ERROR_ALREADY_EXISTS)
            return last_error();
    }
    if (raw == INVALID_HANDLE_VALUE) return last_error();
    HRESULT hr = S_OK;
    {
        Handle output(raw);
        DWORD written = 0;
        if (!WriteFile(output.get(), file.bytes.data, static_cast<DWORD>(file.bytes.size), &written, nullptr))
            hr = last_error();
        else if (written != file.bytes.size) hr = HRESULT_FROM_WIN32(ERROR_WRITE_FAULT);
        else if (!FlushFileBuffers(output.get())) hr = last_error();
    }
    // Publish only complete sibling files; another writer may publish first.
    if (SUCCEEDED(hr) && !MoveFileExW(temporary.c_str(), path.c_str(),
                                     MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        hr = last_error();
        if (SUCCEEDED(verify_file(path, file))) hr = S_OK;
    }
    DeleteFileW(temporary.c_str());
    if (FAILED(hr)) return hr;
    return verify_file(path, file);
}

struct ResourceAsset {
    int id;
    const wchar_t* name;
    const char* sha256;
};

const ResourceAsset kResources[] = {
    {IDR_AI_ENCODER, L"mobile_sam_image_encoder.onnx", "580f5fb648ea1062c0aabc26217aed56921985f03f0cbbd852bba81d760cc749"},
    {IDR_AI_DECODER, L"sam_mask_decoder_multi.onnx", "8976b90a87ba50a6a72217a5ff994f7d25ce16f2229fcc1ed259e1294c622ffe"},
    {IDR_AI_RUNTIME, L"onnxruntime.dll", "462ea8e85b881b26388c595f96b1b9b39e57565aa4725fe29136695c1ead179f"},
    {IDR_AI_PROVIDERS, L"onnxruntime_providers_shared.dll", "2bd2e339386d268a3770b0214844ea94824194652319ab11064a4ef13f9a4abb"},
    {IDR_AI_MSVCP, L"msvcp140.dll", "0f885b509a685d2bbfa652fed26b5fb31d88fbdab0a978c641d1c7b8aa460aa9"},
    {IDR_AI_MSVCP1, L"msvcp140_1.dll", "bfad5aef4c63a669e3c140655cdfdf395b6c979b400a447bd5dcb65ed8826c3d"},
    {IDR_AI_VCRUNTIME, L"vcruntime140.dll", "d5e4d9a3e835fa679450145d6a7d94e36573a509317111904d9b3712c30d9066"},
    {IDR_AI_VCRUNTIME1, L"vcruntime140_1.dll", "1f2d41c4aa5db0bc33ebf7b66d72943a817d7ce6cbe880502a9403823633093f"},
    {IDR_AI_NOTICES, L"THIRD-PARTY-NOTICES.txt", "44389b20f3d38c74b353b9b2d8fb9d58cea83f6787822c91c9544d6bb46c6f54"},
    {IDR_AI_TRACKING_BACKBONE, L"nanotrack_backbone.dynamic-spatial.onnx", "80dde229de73b62a2fea8093b67a674550f036e86f094c75abfac06818fa69fc"},
    {IDR_AI_TRACKING_HEAD, L"nanotrack_head.onnx", "75357903be3f4817c965af16cb5a11fd32b1467f597a408405a98635ac63f61d"},
    {IDR_AI_DETECTION, L"nanodet-plus-m_416.onnx", "59d2f166088889c902f523bf08079391993491324f0d84847e3c4016a8f7cc3d"},
    {IDR_AI_DETECTION_LICENSE, L"NanoDet-LICENSE.txt", "b074cca89569a8f57266e4ee8f81a0c728433d5525d98608ff708fec91034312"},
    {IDR_AI_DETECTION_NOTICE, L"NanoDet-NOTICE.txt", "ab7f4276a9c2e754a613eabdc0affb8ab34f9731f955ce83ca3b541d5cfc9611"}
};

HRESULT resource_view(int id, AiAssetView& bytes) {
    HMODULE module = GetModuleHandleW(nullptr);
    HRSRC resource = FindResourceW(module, MAKEINTRESOURCEW(id), RT_RCDATA);
    if (!resource) return last_error();
    HGLOBAL loaded = LoadResource(module, resource);
    if (!loaded) return last_error();
    bytes = {static_cast<const unsigned char*>(LockResource(loaded)), SizeofResource(module, resource)};
    return bytes.data && bytes.size ? S_OK : HRESULT_FROM_WIN32(ERROR_RESOURCE_DATA_NOT_FOUND);
}

} // namespace

HRESULT materialize_ai_files(const std::vector<AiCachedFile>& files,
                             const std::wstring& directory) {
    // Reject the entire untrusted batch before any filesystem mutation.
    HRESULT hr = validate_files(files);
    if (FAILED(hr)) return hr;
    if (directory.empty() || !std::filesystem::path(directory).is_absolute()) return E_INVALIDARG;
    std::error_code error;
    std::filesystem::create_directories(directory, error);
    if (error) return HRESULT_FROM_WIN32(static_cast<DWORD>(error.value()));
    for (const auto& file : files) {
        hr = export_file((std::filesystem::path(directory) / file.name).wstring(), file);
        if (FAILED(hr)) return hr;
    }
    return S_OK;
}

HRESULT load_ai_assets(AiAssets& assets) {
    assets = {};
    std::vector<AiCachedFile> resources;
    for (const auto& entry : kResources) {
        AiAssetView view;
        HRESULT hr = resource_view(entry.id, view);
        if (FAILED(hr)) return hr;
        resources.push_back({entry.name, view, entry.sha256});
    }
    HRESULT hr = validate_files(resources);
    if (FAILED(hr)) return hr;
    std::string bundle;
    std::vector<AiCachedFile> runtime;
    for (size_t i = 2; i < 8; ++i) {
        runtime.push_back(resources[i]);
        bundle += resources[i].sha256;
    }
    std::string bundle_hash;
    hr = hash_bytes({reinterpret_cast<const unsigned char*>(bundle.data()), bundle.size()}, bundle_hash);
    if (FAILED(hr)) return hr;
    PWSTR local = nullptr;
    hr = SHGetKnownFolderPath(FOLDERID_LocalAppData, KF_FLAG_CREATE, nullptr, &local);
    if (FAILED(hr)) return hr;
    std::filesystem::path directory(local);
    CoTaskMemFree(local);
    directory /= L"TYcapture-AI";
    directory /= L"Runtime";
    directory /= std::wstring(bundle_hash.begin(), bundle_hash.end());
    hr = materialize_ai_files(runtime, directory.wstring());
    if (FAILED(hr)) return hr;
    assets.encoder = resources[0].bytes;
    assets.decoder = resources[1].bytes;
    assets.tracking_backbone = resources[9].bytes;
    assets.tracking_head = resources[10].bytes;
    assets.detection_model = resources[11].bytes;
    assets.runtime_path = (directory / L"onnxruntime.dll").wstring();
    return S_OK;
}
