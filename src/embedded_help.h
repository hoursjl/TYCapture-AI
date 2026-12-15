#pragma once

#include <windows.h>
#include <string>

namespace tycapture {
// Export embedded help files and return the HTML path.
HRESULT embedded_help_path(std::wstring& path);
}
