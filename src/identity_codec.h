#pragma once

#include <windows.h>
#include <string>
#include <string_view>

namespace tycapture {

HRESULT encode_identity(std::wstring_view input, std::string& output);
HRESULT decode_identity(std::string_view input, std::wstring& output);

}
