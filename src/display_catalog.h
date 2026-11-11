#pragma once

#include <windows.h>
#include <string>
#include <vector>

namespace tycapture {
struct Display {
    std::wstring name;
    RECT bounds{};
    bool primary = false;
};
HRESULT enumerate_displays(std::vector<Display>& displays);
bool find_display(const std::vector<Display>& displays, const std::wstring& name, RECT& bounds);
}
