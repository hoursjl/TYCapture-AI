#pragma once

#include <windows.h>
#include <string>

namespace tycapture {
// Export all embedded help files and return the requested document path.
HRESULT embedded_help_path(bool pdf, std::wstring& path);
}
