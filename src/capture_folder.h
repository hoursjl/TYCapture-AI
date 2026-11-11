#pragma once

#include <windows.h>
#include <shobjidl.h>
#include <string>

namespace tycapture {
HRESULT capture_folder(const std::wstring& file, IShellItem** folder);
}
