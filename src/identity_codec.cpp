#include "identity_codec.h"
#include <wincrypt.h>
#include <algorithm>
#include <vector>

namespace tycapture {

HRESULT encode_identity(std::wstring_view input, std::string& output) {
    if (input.empty() || input.size() > 32768 || input.find(L'\0') != std::wstring_view::npos) return E_INVALIDARG;
    const int size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, input.data(), static_cast<int>(input.size()), nullptr, 0, nullptr, nullptr);
    if (!size) return HRESULT_FROM_WIN32(GetLastError());
    std::string utf8(static_cast<size_t>(size), '\0');
    if (!WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, input.data(), static_cast<int>(input.size()), utf8.data(), size, nullptr, nullptr)) return HRESULT_FROM_WIN32(GetLastError());
    DWORD length = 0;
    if (!CryptBinaryToStringA(reinterpret_cast<const BYTE*>(utf8.data()), static_cast<DWORD>(utf8.size()), CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF, nullptr, &length)) return HRESULT_FROM_WIN32(GetLastError());
    std::string encoded(length, '\0');
    if (!CryptBinaryToStringA(reinterpret_cast<const BYTE*>(utf8.data()), static_cast<DWORD>(utf8.size()), CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF, encoded.data(), &length)) return HRESULT_FROM_WIN32(GetLastError());
    encoded.resize(length);
    output = std::move(encoded);
    return S_OK;
}

HRESULT decode_identity(std::string_view input, std::wstring& output) {
    if (input.empty() || input.size() > 1024 || input.size() % 4 != 0) return E_INVALIDARG;
    for (const char c : input) if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '+' || c == '/' || c == '=')) return E_INVALIDARG;
    DWORD bytes = 0;
    if (!CryptStringToBinaryA(input.data(), static_cast<DWORD>(input.size()), CRYPT_STRING_BASE64 | CRYPT_STRING_STRICT, nullptr, &bytes, nullptr, nullptr) || !bytes) return E_INVALIDARG;
    std::vector<BYTE> utf8(bytes);
    if (!CryptStringToBinaryA(input.data(), static_cast<DWORD>(input.size()), CRYPT_STRING_BASE64 | CRYPT_STRING_STRICT, utf8.data(), &bytes, nullptr, nullptr)) return E_INVALIDARG;
    if (std::find(utf8.begin(), utf8.end(), 0) != utf8.end()) return E_INVALIDARG;
    const int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, reinterpret_cast<const char*>(utf8.data()), static_cast<int>(bytes), nullptr, 0);
    if (!count) return E_INVALIDARG;
    std::wstring text(static_cast<size_t>(count), L'\0');
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, reinterpret_cast<const char*>(utf8.data()), static_cast<int>(bytes), text.data(), count)) return E_INVALIDARG;
    std::string canonical;
    if (FAILED(encode_identity(text, canonical)) || canonical != input) return E_INVALIDARG;
    output = std::move(text);
    return S_OK;
}

}
