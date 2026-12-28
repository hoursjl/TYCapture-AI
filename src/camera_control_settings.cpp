#include "camera_control_settings.h"
#include "agent_protocol.h"
#include "preview.h"
#include <wincrypt.h>
#include <algorithm>
#include <cstring>
#include <new>

namespace tycapture {
namespace {
constexpr size_t kMaxId = 4096;
constexpr size_t kMaxControls = 17;
constexpr DWORD kVersion = 1;
constexpr DWORD kAutoTuneVersion = 2;
constexpr DWORD kAutoTuneFlag = 0x80000000;

bool valid_device(const std::wstring& id) {
    return !id.empty() && id.size() <= kMaxId && id.find(L'\0') == std::wstring::npos;
}
bool valid_controls(const SavedCameraControls& controls) {
    if (controls.empty() || controls.size() > kMaxControls) return false;
    for (size_t i = 0; i < controls.size(); ++i) {
        const auto& item = controls[i];
        if (item.flags != VideoProcAmp_Flags_Auto && item.flags != VideoProcAmp_Flags_Manual) return false;
        if (item.kind == ControlKind::VideoProcAmp) {
            if (item.property < VideoProcAmp_Brightness || item.property > VideoProcAmp_Gain) return false;
        } else if (item.kind == ControlKind::Camera) {
            if (item.property < CameraControl_Pan || item.property > CameraControl_Focus) return false;
        } else return false;
        for (size_t j = 0; j < i; ++j)
            if (controls[j].kind == item.kind && controls[j].property == item.property) return false;
    }
    return true;
}
HRESULT value_name(const std::wstring& id, std::wstring& name) {
    HCRYPTPROV provider = 0; HCRYPTHASH hash = 0;
    if (!CryptAcquireContextW(&provider, nullptr, nullptr, PROV_RSA_AES, CRYPT_VERIFYCONTEXT)) return HRESULT_FROM_WIN32(GetLastError());
    HRESULT hr = S_OK;
    if (!CryptCreateHash(provider, CALG_SHA_256, 0, 0, &hash)) hr = HRESULT_FROM_WIN32(GetLastError());
    if (SUCCEEDED(hr) && !CryptHashData(hash, reinterpret_cast<const BYTE*>(id.data()), static_cast<DWORD>(id.size() * sizeof(wchar_t)), 0)) hr = HRESULT_FROM_WIN32(GetLastError());
    BYTE digest[32]{}; DWORD length = sizeof(digest);
    if (SUCCEEDED(hr) && (!CryptGetHashParam(hash, HP_HASHVAL, digest, &length, 0) || length != sizeof(digest))) hr = E_FAIL;
    if (hash) CryptDestroyHash(hash);
    CryptReleaseContext(provider, 0);
    if (FAILED(hr)) return hr;
    static const wchar_t hex[] = L"0123456789abcdef";
    name = L"CameraControls_";
    for (BYTE b : digest) { name.push_back(hex[b >> 4]); name.push_back(hex[b & 15]); }
    return S_OK;
}
}

bool valid_manual_control_value(const VideoControl& control, long value) {
    return control.step > 0 && value >= control.minimum && value <= control.maximum &&
        (static_cast<long long>(value) - control.minimum) % control.step == 0;
}

long default_control_mode(const VideoControl& control) {
    if (control.capabilities & VideoProcAmp_Flags_Auto) return VideoProcAmp_Flags_Auto;
    if ((control.capabilities & VideoProcAmp_Flags_Manual) && valid_manual_control_value(control, control.default_value)) {
        return VideoProcAmp_Flags_Manual;
    }
    return 0;
}

bool valid_camera_control_setting(const VideoControl& control, long value, long flags) {
    if (!(control.capabilities & flags)) return false;
    return flags == VideoProcAmp_Flags_Auto ||
        (flags == VideoProcAmp_Flags_Manual && valid_manual_control_value(control, value));
}

bool CameraControlSaveOverrides::keep(const SavedCameraControl& original) {
    if (find(original.kind, original.property)) return false;
    entries_.push_back(original);
    return true;
}

const SavedCameraControl* CameraControlSaveOverrides::find(ControlKind kind, long property) const {
    const auto entry = std::find_if(entries_.begin(), entries_.end(), [=](const auto& item) {
        return item.kind == kind && item.property == property;
    });
    return entry == entries_.end() ? nullptr : &*entry;
}

void CameraControlSaveOverrides::erase(ControlKind kind, long property) {
    entries_.erase(std::remove_if(entries_.begin(), entries_.end(), [=](const auto& item) {
        return item.kind == kind && item.property == property;
    }), entries_.end());
}

HRESULT update_camera_control(HKEY key, const std::wstring& device_id, const SavedCameraControl& control) {
    try { return update_camera_controls(key, device_id, {control}); }
    catch (const std::bad_alloc&) { return E_OUTOFMEMORY; }
}

HRESULT update_camera_controls(HKEY key, const std::wstring& device_id, const SavedCameraControls& updates) {
    if (!valid_controls(updates)) return E_INVALIDARG;
    SavedCameraControls controls;
    const HRESULT hr = load_camera_controls(key, device_id, controls);
    if (FAILED(hr)) return hr;
    try {
        for (const auto& update : updates) {
            const auto existing = std::find_if(controls.begin(), controls.end(), [&](const SavedCameraControl& item) {
                return item.kind == update.kind && item.property == update.property;
            });
            if (existing == controls.end()) controls.push_back(update);
            else {
                const bool auto_tune = existing->auto_tune || update.auto_tune;
                *existing = update;
                existing->auto_tune = auto_tune;
            }
        }
        return save_camera_controls(key, device_id, controls);
    } catch (const std::bad_alloc&) { return E_OUTOFMEMORY; }
}

HRESULT save_camera_controls(HKEY key, const std::wstring& device_id, const SavedCameraControls& controls) {
    if (!key || !valid_device(device_id) || !valid_controls(controls)) return E_INVALIDARG;
    try {
        std::wstring name; HRESULT hr = value_name(device_id, name);
        if (FAILED(hr)) return hr;
        const bool contains_tune = std::any_of(controls.begin(), controls.end(), [](const auto& item) { return item.auto_tune; });
        const DWORD header[] = {contains_tune ? kAutoTuneVersion : kVersion, static_cast<DWORD>(device_id.size()), static_cast<DWORD>(controls.size())};
        const size_t id_bytes = device_id.size() * sizeof(wchar_t);
        std::vector<BYTE> bytes(sizeof(header) + id_bytes + controls.size() * 4 * sizeof(DWORD));
        std::memcpy(bytes.data(), header, sizeof(header));
        std::memcpy(bytes.data() + sizeof(header), device_id.data(), id_bytes);
        size_t offset = sizeof(header) + id_bytes;
        for (const auto& item : controls) {
            const DWORD fields[] = {static_cast<DWORD>(item.kind), static_cast<DWORD>(item.property), static_cast<DWORD>(item.value), static_cast<DWORD>(item.flags) | (item.auto_tune ? kAutoTuneFlag : 0)};
            std::memcpy(bytes.data() + offset, fields, sizeof(fields)); offset += sizeof(fields);
        }
        const LSTATUS error = RegSetValueExW(key, name.c_str(), 0, REG_BINARY, bytes.data(), static_cast<DWORD>(bytes.size()));
        return error == ERROR_SUCCESS ? S_OK : HRESULT_FROM_WIN32(error);
    } catch (const std::bad_alloc&) { return E_OUTOFMEMORY; }
}

HRESULT load_camera_controls(HKEY key, const std::wstring& device_id, SavedCameraControls& controls) {
    if (!key || !valid_device(device_id)) return E_INVALIDARG;
    try {
        std::wstring name; HRESULT hr = value_name(device_id, name);
        if (FAILED(hr)) return hr;
        DWORD type = 0, size = 0;
        LSTATUS error = RegQueryValueExW(key, name.c_str(), nullptr, &type, nullptr, &size);
        if (error == ERROR_FILE_NOT_FOUND) return S_FALSE;
        if (error != ERROR_SUCCESS) return HRESULT_FROM_WIN32(error);
        if (type != REG_BINARY || size < 3 * sizeof(DWORD) || size > 3 * sizeof(DWORD) + kMaxId * sizeof(wchar_t) + kMaxControls * 4 * sizeof(DWORD)) return HRESULT_FROM_WIN32(ERROR_INVALID_DATA);
        std::vector<BYTE> bytes(size);
        error = RegQueryValueExW(key, name.c_str(), nullptr, &type, bytes.data(), &size);
        if (error != ERROR_SUCCESS) return HRESULT_FROM_WIN32(error);
        if (type != REG_BINARY || size != bytes.size()) return HRESULT_FROM_WIN32(ERROR_INVALID_DATA);
        DWORD header[3]{}; std::memcpy(header, bytes.data(), sizeof(header));
        const size_t id_bytes = device_id.size() * sizeof(wchar_t);
        if ((header[0] != kVersion && header[0] != kAutoTuneVersion) || header[1] != device_id.size() || header[2] > kMaxControls ||
            size != sizeof(header) + id_bytes + header[2] * 4 * sizeof(DWORD) ||
            std::memcmp(bytes.data() + sizeof(header), device_id.data(), id_bytes) != 0) return HRESULT_FROM_WIN32(ERROR_INVALID_DATA);
        SavedCameraControls parsed;
        size_t offset = sizeof(header) + id_bytes;
        for (DWORD i = 0; i < header[2]; ++i) {
            DWORD fields[4]{}; std::memcpy(fields, bytes.data() + offset, sizeof(fields)); offset += sizeof(fields);
            parsed.push_back({static_cast<ControlKind>(fields[0]), static_cast<long>(fields[1]), static_cast<long>(fields[2]),
                static_cast<long>(header[0] == kAutoTuneVersion ? fields[3] & ~kAutoTuneFlag : fields[3]),
                header[0] == kAutoTuneVersion && (fields[3] & kAutoTuneFlag) != 0});
        }
        if (!valid_controls(parsed)) return HRESULT_FROM_WIN32(ERROR_INVALID_DATA);
        controls = std::move(parsed);
        return S_OK;
    } catch (const std::bad_alloc&) { return E_OUTOFMEMORY; }
}
}
