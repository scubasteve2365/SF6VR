#pragma once

// SF6VR: the game only resizes its swap chain to the eye size in windowed mode (RE_NOTES 2026-11-26), so before the game
// reads its config.ini the mod sets WindowMode=Normal when VR is installed (openxr_loader.dll next to the exe).
// The first value found is kept in reframework\data\sf6vr_original_windowmode.txt so it can be put back.
// Runs at the very start of the startup thread; the result is logged once the log exists (sf6vr::startup_log()).

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include <Windows.h>

namespace sf6vr {
inline std::string& startup_log() {
    static std::string s{};
    return s;
}

inline void force_windowed_mode() {
    wchar_t exe_path[MAX_PATH]{};
    GetModuleFileNameW(nullptr, exe_path, MAX_PATH);
    const auto dir = std::filesystem::path{exe_path}.parent_path();

    if (std::wstring{exe_path}.find(L"StreetFighter6") == std::wstring::npos) {
        return;
    }

    std::error_code ec{};
    if (!std::filesystem::exists(dir / "openxr_loader.dll", ec)) {
        startup_log() = "WINDOWMODE not changed: no openxr_loader.dll, VR not installed";
        return;
    }

    const auto cfg = dir / "config.ini";
    std::ifstream in{cfg, std::ios::binary};
    if (!in) {
        startup_log() = "WINDOWMODE config.ini not found (first start?): the game makes it; windowed is set next start";
        return;
    }
    std::stringstream ss{};
    ss << in.rdbuf();
    in.close();
    auto text = ss.str();

    const auto pos = text.find("WindowMode=");
    if (pos == std::string::npos) {
        startup_log() = "WINDOWMODE no WindowMode line in config.ini";
        return;
    }
    const auto eol = text.find_first_of("\r\n", pos);
    const auto value = text.substr(pos + 11, (eol == std::string::npos ? text.size() : eol) - (pos + 11));

    if (value == "Normal") {
        startup_log() = "WINDOWMODE already Normal (windowed)";
        return;
    }

    const auto keep = dir / "reframework" / "data" / "sf6vr_original_windowmode.txt";
    std::filesystem::create_directories(keep.parent_path(), ec);
    if (!std::filesystem::exists(keep, ec)) {
        std::ofstream{keep} << value << "\n";
    }

    text.replace(pos + 11, value.size(), "Normal");
    std::ofstream out{cfg, std::ios::binary | std::ios::trunc};
    out << text;
    startup_log() = "WINDOWMODE was " + value + ", set to Normal (windowed) so the eyes render at the headset's size; original kept in " + keep.string();
}
}
