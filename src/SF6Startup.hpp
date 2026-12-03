#pragma once

// SF6VR: the game only resizes its swap chain to the eye size in windowed mode (RE_NOTES 2026-11-26), so before the game
// reads its config.ini the mod sets WindowMode=Normal when VR is installed (openxr_loader.dll next to the exe).
// The first value found is kept in reframework\data\sf6vr_original_windowmode.txt so it can be put back.
// Runs at the very start of the startup thread; the result is logged once the log exists (sf6vr::startup_log()).

#include <atomic>
#include <memory>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include <Windows.h>
#include <cmath>
#include <vector>


namespace sf6vr {

inline std::string& startup_log() {
    static std::string s{};
    return s;
}

inline std::string& eyesize_note() {
    static std::string s{};
    return s;
}

inline std::filesystem::path eyesize_cache(const std::filesystem::path& dir);

// v1.0 build 21: the eye size REFramework will render, asked before the game reads config.ini so the first VR launch is
// already full size (no "restart once"). sf6vr_eyesize.exe asks the OpenXR runtime in its own process (build 2 did this
// inside the game and hung it on RigA); the mod waits at most 20 s, then stops it and keeps the last saved size.
// Called from DllMain, so the game cannot read config.ini first. Writes reframework\data\sf6vr_eyesize.txt.
inline void refresh_eye_size() {
    wchar_t exe_path[MAX_PATH]{};
    GetModuleFileNameW(nullptr, exe_path, MAX_PATH);
    const auto dir = std::filesystem::path{exe_path}.parent_path();
    if (std::wstring{exe_path}.find(L"StreetFighter6") == std::wstring::npos || getenv("SF6VR_LAB_SKIP_EYESIZE") != nullptr) {
        return;
    }
    std::error_code ec{};
    const auto helper = dir / "sf6vr_eyesize.exe";
    if (!std::filesystem::exists(dir / "openxr_loader.dll", ec) || !std::filesystem::exists(helper, ec)) {
        eyesize_note() = "EYEASK helper or openxr_loader.dll missing: using the last saved eye size";
        return;
    }
    const auto out = dir / "reframework" / "data" / "sf6vr_eyesize_ask.txt";
    std::filesystem::create_directories(out.parent_path(), ec);
    uint32_t old_w = 0, old_h = 0;
    {
        std::ifstream c{eyesize_cache(dir)};
        c >> old_w >> old_h;
    }
    // Time limit: 20 s when no size is saved (first VR launch), 6 s otherwise (the saved size is almost always right).
    // SteamVR refuses new instances for about 25 s after an app closes (RigB 2026-11-30: first refusal took 20 s, later
    // ones 0.15 s), so the helper is asked again every second until the limit.
    const uint64_t budget = (old_w > 0 && old_h > 0) ? 6000 : 20000;
    const auto t0 = GetTickCount64();
    DWORD rc = 999;
    int tries = 0;
    while (rc != 0) {
        const auto used = GetTickCount64() - t0;
        if (used + 200 >= budget) {
            break;
        }
        ++tries;
        std::filesystem::remove(out, ec);
        std::wstring cmd = L"\"" + helper.wstring() + L"\" \"" + out.wstring() + L"\"";
        STARTUPINFOW si{sizeof(si)};
        PROCESS_INFORMATION pi{};
        if (!CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, dir.c_str(), &si, &pi)) {
            eyesize_note() = "EYEASK helper did not start (" + std::to_string(GetLastError()) + "): using the last saved eye size";
            return;
        }
        if (WaitForSingleObject(pi.hProcess, (DWORD)(budget - used)) == WAIT_TIMEOUT) {
            TerminateProcess(pi.hProcess, 1);
            WaitForSingleObject(pi.hProcess, 2000);
            rc = 998;
        } else {
            GetExitCodeProcess(pi.hProcess, &rc);
        }
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        if (rc != 0) {
            Sleep(1000);
        }
    }
    const auto ms = std::to_string(GetTickCount64() - t0);
    uint32_t rw = 0, rh = 0;
    {
        std::ifstream f{out};
        f >> rw >> rh;
    }
    if (rc != 0 || rw == 0 || rh == 0) {
        eyesize_note() = std::string{"EYEASK no answer from the headset ("} + (rc == 998 ? "stopped at the time limit" : "code " + std::to_string(rc)) +
            ", " + ms + " ms, " + std::to_string(tries) + " tries): using the last saved eye size";
        return;
    }
    float scale = 1.0f;
    {
        std::ifstream fw{dir / "re2_fw_config.txt"};
        std::string line{};
        while (std::getline(fw, line)) {
            if (line.rfind("VR_OpenXRResolutionScale=", 0) == 0) {
                try { scale = std::stof(line.substr(25)); } catch (...) {}
            }
        }
    }
    // same rounding as REFramework (OpenXR::get_width/height: (uint32_t)(recommended * scale))
    const auto w = (uint32_t)((float)rw * scale);
    const auto h = (uint32_t)((float)rh * scale);
    std::ofstream{eyesize_cache(dir)} << w << " " << h << "\n";
    eyesize_note() = "EYEASK headset " + std::to_string(rw) + "x" + std::to_string(rh) + " x Resolution " + std::to_string(scale) +
        " = " + std::to_string(w) + "x" + std::to_string(h) + " (" + ms + " ms, " + std::to_string(tries) + " tries)";
}

// Insert opens the SF6VR menu (Steve 2026-11-25), so REFramework's own menu moves to F2 when it is still on Insert (45).
inline std::string move_reframework_menu_key(const std::filesystem::path& dir) {
    const auto p = dir / "re2_fw_config.txt";
    std::ifstream in{p, std::ios::binary};
    if (!in) {
        std::ofstream{p, std::ios::binary} << "REFrameworkConfig_MenuKey_V2=113\n";
        return "MENUKEY REFramework's own menu set to F2 (new config)";
    }
    std::stringstream ss{};
    ss << in.rdbuf();
    in.close();
    auto t = ss.str();
    const auto k = t.find("REFrameworkConfig_MenuKey_V2=45");
    if (k == std::string::npos) {
        return "MENUKEY REFramework's own menu key left as it is (not Insert)";
    }
    t.replace(k, 31, "REFrameworkConfig_MenuKey_V2=113");
    std::ofstream{p, std::ios::binary | std::ios::trunc} << t;
    return "MENUKEY REFramework's own menu moved from Insert to F2 (Insert opens the SF6 VR menu)";
}

// Build 24: REFramework's own menu is closed and remembered at every VR start. It is invisible in the headset, and with
// RememberMenuState=false it opened on every start (REFramework.hpp m_draw_ui{true}) and took the keyboard: Steve could not
// type the World Tour name (RigA log 2026-12-03, games\SF6VR\notes\keyboard_vr.md). Runs before REFramework loads its config.
inline std::string close_reframework_menu(const std::filesystem::path& dir) {
    const auto p = dir / "re2_fw_config.txt";
    std::string t{};
    {
        std::ifstream in{p, std::ios::binary};
        if (in) {
            std::stringstream ss{};
            ss << in.rdbuf();
            t = ss.str();
        }
    }
    // set "key=value" on its own line; returns the old value, or "missing" when there was no such line
    auto set_line = [&](const std::string& key, const std::string& value) -> std::string {
        const auto k = key + "=";
        size_t pos = (t.rfind(k, 0) == 0) ? 0 : t.find("\n" + k);
        if (pos == std::string::npos) {
            if (!t.empty() && t.back() != '\n') {
                t += "\n";
            }
            t += k + value + "\n";
            return "missing";
        }
        if (pos != 0) {
            pos += 1;
        }
        auto eol = t.find_first_of("\r\n", pos);
        if (eol == std::string::npos) {
            eol = t.size();
        }
        const auto old = t.substr(pos + k.size(), eol - (pos + k.size()));
        t.replace(pos + k.size(), old.size(), value);
        return old;
    };
    const auto old_remember = set_line("REFrameworkConfig_RememberMenuState", "true");
    const auto old_open = set_line("REFrameworkConfig_MenuOpen", "false");
    std::ofstream{p, std::ios::binary | std::ios::trunc} << t;
    return "FWMENU REFramework's own menu set closed at start (was RememberMenuState=" + old_remember + ", MenuOpen=" + old_open + ")";
}

// Where the mod keeps the eye size of the last VR start (written by VR.cpp once OpenXR knows it)
inline std::filesystem::path eyesize_cache(const std::filesystem::path& dir) {
    return dir / "reframework" / "data" / "sf6vr_eyesize.txt";
}

// Sets NormalWindowResolution in the [RenderConfig] section of the config text (the game reads it only there). Removes stray
// copies elsewhere (v1.0 clean-install test, 2026-11-30: a fresh config.ini got the line under [Graphics] and kept 1920x1080).
// Adds the section when it is missing. Returns a log note.
inline std::string set_window_resolution(std::string& text, uint32_t w, uint32_t h) {
    char res[96]{};
    sprintf_s(res, "(%u.000000,%u.000000)", w, h);
    const std::string eol = text.find("\r\n") != std::string::npos ? "\r\n" : "\n";
    const std::string key = "NormalWindowResolution=";
    auto section_start = text.find("[RenderConfig]");
    auto section_end = [&](size_t from) {
        const auto n = text.find("\n[", from);
        return n == std::string::npos ? text.size() : n + 1;
    };
    // remove the key outside [RenderConfig]
    int removed = 0;
    for (size_t pos = 0; (pos = text.find(key, pos)) != std::string::npos;) {
        const bool inside = section_start != std::string::npos && pos > section_start && pos < section_end(section_start + 1);
        const bool line_start = pos == 0 || text[pos - 1] == '\n';
        if (!inside && line_start) {
            auto e = text.find('\n', pos);
            text.erase(pos, (e == std::string::npos ? text.size() : e + 1) - pos);
            ++removed;
            section_start = text.find("[RenderConfig]");
            continue;
        }
        pos += key.size();
    }
    if (section_start == std::string::npos) {
        if (!text.empty() && text.back() != '\n') text += eol;
        text += "[RenderConfig]" + eol + key + res + eol;
        return std::string{"[RenderConfig] section added with "} + key + res + (removed ? " (stray copies removed)" : "");
    }
    const auto end = section_end(section_start + 1);
    const auto rp = text.find(key, section_start);
    if (rp != std::string::npos && rp < end) {
        const auto re = text.find_first_of("\r\n", rp);
        const auto old_res = text.substr(rp + key.size(), (re == std::string::npos ? text.size() : re) - (rp + key.size()));
        text.replace(rp + key.size(), old_res.size(), res);
        return "NormalWindowResolution " + old_res + " -> " + res + (removed ? " (stray copies removed)" : "");
    }
    auto he = text.find('\n', section_start);
    he = he == std::string::npos ? text.size() : he + 1;
    text.insert(he, key + res + eol);
    return std::string{"NormalWindowResolution line added to [RenderConfig]: "} + res + (removed ? " (stray copies removed)" : "");
}

inline void force_windowed_mode() {
    wchar_t exe_path[MAX_PATH]{};
    GetModuleFileNameW(nullptr, exe_path, MAX_PATH);
    const auto dir = std::filesystem::path{exe_path}.parent_path();

    if (std::wstring{exe_path}.find(L"StreetFighter6") == std::wstring::npos) {
        return;
    }

    if (getenv("SF6VR_LAB_SKIP_EYESIZE") != nullptr) {
        startup_log() = "WINDOWMODE lab switch SF6VR_LAB_SKIP_EYESIZE: config.ini not touched";
        return;
    }

    std::error_code ec{};
    if (!std::filesystem::exists(dir / "openxr_loader.dll", ec)) {
        startup_log() = "WINDOWMODE not changed: no openxr_loader.dll, VR not installed";
        return;
    }

    const auto cfg = dir / "config.ini";
    std::ifstream in{cfg, std::ios::binary};
    std::string text{};
    std::string first_note{};
    if (!in) {
        // first start of the game on this PC: the game makes config.ini; start it with the two lines VR needs
        text = "[RenderConfig]\r\nWindowMode=Normal\r\n";
        first_note = "config.ini not found (first start of the game): made with WindowMode=Normal; ";
    } else {
        std::stringstream ss{};
        ss << in.rdbuf();
        in.close();
        text = ss.str();
    }

    const auto pos = text.find("WindowMode=");
    if (pos == std::string::npos) {
        startup_log() = "WINDOWMODE no WindowMode line in config.ini";
        return;
    }
    const auto eol = text.find_first_of("\r\n", pos);
    const auto value = text.substr(pos + 11, (eol == std::string::npos ? text.size() : eol) - (pos + 11));

    std::string msg{};
    if (value == "Normal") {
        msg = "WINDOWMODE already Normal (windowed)";
    } else {
    const auto keep = dir / "reframework" / "data" / "sf6vr_original_windowmode.txt";
    std::filesystem::create_directories(keep.parent_path(), ec);
    if (!std::filesystem::exists(keep, ec)) {
        std::ofstream{keep} << value << "\n";
    }

    text.replace(pos + 11, value.size(), "Normal");
    msg = "WINDOWMODE was " + value + ", set to Normal (windowed) so the eyes render at the headset's size; original kept in " + keep.string();
    }

    // The game draws at NormalWindowResolution: make it the eye size (else it draws in a corner of the eye image). The game reads
    // config.ini about a second after start, and asking the runtime can take longer while SteamVR starts (RigA build 1 lost that
    // race), so the eye size of the last VR start is written at once, then the runtime is asked and the file updated if it differs.
    uint32_t cw = 0, ch = 0;
    {
        std::ifstream c{eyesize_cache(dir)};
        c >> cw >> ch;
    }
    if (cw > 0 && ch > 0) {
        msg += "; EYESIZE from the last VR start " + std::to_string(cw) + "x" + std::to_string(ch) + ": " + set_window_resolution(text, cw, ch);
        std::ofstream{cfg, std::ios::binary | std::ios::trunc} << text;
    }
    // Build 21: refresh_eye_size() (DllMain) has already put the headset's answer in the cache when the headset answered.
    // Build 3: no OpenXR call here any more. On Steve's RigA (build 2, 2026-11-27) the game never opened its window and the mod's
    // log was never created: the startup thread was stuck in the runtime query (OpenXR loader and SteamVR loading DLLs while the
    // game starts). The eye size now comes only from the last VR start; VR.cpp writes it, and config.ini, once OpenXR is running.
    if (cw == 0 || ch == 0) {
        msg += "; EYESIZE no eye size saved and no answer from the headset: set once VR runs, full picture from the next start";
    }

    std::ofstream out{cfg, std::ios::binary | std::ios::trunc};
    out << text;
    startup_log() = first_note + msg + "; " + move_reframework_menu_key(dir) + "; " + close_reframework_menu(dir) + (eyesize_note().empty() ? "" : "; " + eyesize_note());
}
}
