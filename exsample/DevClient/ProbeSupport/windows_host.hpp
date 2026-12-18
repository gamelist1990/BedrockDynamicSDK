#pragma once

#include "session.hpp"

#include <windows.h>
#include <knownfolders.h>
#include <shlobj.h>

#include <chrono>
#include <cstdlib>
#include <memory>
#include <stdexcept>
#include <thread>

namespace probe {

struct WindowsHost {
    std::filesystem::path documents() const {
        PWSTR raw{};
        const auto result = SHGetKnownFolderPath(FOLDERID_Documents, KF_FLAG_CREATE, nullptr, &raw);
        const std::unique_ptr<wchar_t, decltype(&CoTaskMemFree)> owned(raw, &CoTaskMemFree);
        if (FAILED(result) || !owned) throw std::runtime_error("Documents directory unavailable");
        return std::filesystem::path(owned.get());
    }
    std::filesystem::path profileDocuments() const {
        wchar_t* raw{};
        std::size_t length{};
        const auto result = _wdupenv_s(&raw, &length, L"USERPROFILE");
        const std::unique_ptr<wchar_t, decltype(&std::free)> home(raw, &std::free);
        if (result != 0 || !home || length < 2) return {};
        return std::filesystem::path(home.get()) / L"Documents";
    }
    void debug(const std::string& text) const { OutputDebugStringA(text.c_str()); }
    void idle() const { std::this_thread::sleep_for(std::chrono::milliseconds(100)); }
};

using Session = BasicSession<WindowsHost>;

} // namespace probe
