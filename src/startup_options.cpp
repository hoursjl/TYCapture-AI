#include "startup_options.h"
#include <string_view>

namespace tycapture {
namespace {
bool prefix(std::wstring_view text, std::wstring_view expected) {
    if (text.size() < expected.size()) return false;
    for (std::size_t i = 0; i < expected.size(); ++i) {
        wchar_t ch = text[i];
        if (ch >= L'A' && ch <= L'Z') ch += L'a' - L'A';
        if (ch != expected[i]) return false;
    }
    return true;
}
bool number(std::wstring_view text, unsigned int maximum, unsigned int& value) {
    if (text.empty()) return false;
    unsigned int parsed = 0;
    for (wchar_t ch : text) {
        if (ch < L'0' || ch > L'9') return false;
        const auto digit = static_cast<unsigned int>(ch - L'0');
        if (parsed > maximum / 10 || (parsed == maximum / 10 && digit > maximum % 10)) return false;
        parsed = parsed * 10 + digit;
    }
    value = parsed;
    return true;
}
}
bool parse_startup_options(const std::vector<std::wstring>& arguments, StartupOptions& result) {
    StartupOptions parsed{};
    for (const auto& argument : arguments) {
        const std::wstring_view value(argument);
        if (value.size() == 6 && prefix(value, L"/debug")) {
            if (parsed.debug) return false;
            parsed.debug = true;
        } else if (value.size() == 8 && prefix(value, L"/capture")) {
            if (parsed.capture || parsed.snapshot) return false;
            parsed.capture = true;
        } else if (value.size() == 6 && prefix(value, L"/close")) {
            if (parsed.close) return false;
            parsed.close = true;
        } else if (value.size() == 5 && prefix(value, L"/snap")) {
            if (parsed.snapshot || parsed.capture) return false;
            parsed.snapshot = true;
        } else if (prefix(value, L"/snap:")) {
            if (parsed.snapshot || parsed.capture || !number(value.substr(6), 86400000, parsed.snapshot_delay_ms)) return false;
            parsed.snapshot = true;
        } else if (prefix(value, L"/vdevice:")) {
            if (parsed.has_video_device || !number(value.substr(9), 2147483647, parsed.video_device)) return false;
            parsed.has_video_device = true;
        } else return false;
    }
    result = parsed;
    return true;
}
}
