#pragma once

#include <windows.h>
#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

namespace tycapture {

inline constexpr wchar_t kSetupCloseMessageName[] = L"TYcapture-AI.Setup.RequestClose.v1";
inline constexpr LRESULT kSetupCloseAccepted = 1;
inline constexpr LRESULT kSetupCloseBusy = 2;

struct ReleaseUpdate {
    std::string version;
    std::array<unsigned char, 32> sha256{};
    std::uint64_t size = 0;
};

// The release manifest contains the version, SHA-256 and size on separate lines.
bool parse_release_update(std::string_view manifest, ReleaseUpdate& release);
bool release_is_newer(std::string_view candidate, std::string_view current);

struct UpdateTask {
    ~UpdateTask();

    std::atomic<bool> completed{false};
    std::atomic<unsigned int> percent{0};
    HRESULT result = E_FAIL;
    ReleaseUpdate release;
    std::wstring installer;
};

std::shared_ptr<UpdateTask> check_for_update();
std::shared_ptr<UpdateTask> download_update(ReleaseUpdate release);
std::wstring update_install_parameters(std::wstring_view running_exe);
bool launch_update(UpdateTask& task);

}
