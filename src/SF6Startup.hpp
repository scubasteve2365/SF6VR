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
#include <cmath>
#include <vector>

#define XR_USE_PLATFORM_WIN32
#include <openxr/openxr.h>

namespace sf6vr {
inline std::string& startup_log() {
    static std::string s{};
    return s;
}

// The eye size REFramework will render: the runtime's recommended size times VR_OpenXRResolutionScale. Asked from the
// runtime once at startup with a throwaway OpenXR instance (no session), because the game reads config.ini before
// REFramework's own OpenXR start. Returns false when no runtime answers.
inline bool query_eye_size(const std::filesystem::path& dir, uint32_t& w, uint32_t& h, std::string& note) {
    XrInstanceCreateInfo ci{XR_TYPE_INSTANCE_CREATE_INFO};
    strcpy_s(ci.applicationInfo.applicationName, "SF6VR eye size");
    ci.applicationInfo.apiVersion = XR_MAKE_VERSION(1, 0, 0);
    XrInstance inst{XR_NULL_HANDLE};
    auto r = xrCreateInstance(&ci, &inst);
    if (XR_FAILED(r)) {
        note = "xrCreateInstance " + std::to_string((int)r);
        return false;
    }
    XrSystemGetInfo gi{XR_TYPE_SYSTEM_GET_INFO};
    gi.formFactor = XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
    XrSystemId sys{};
    r = xrGetSystem(inst, &gi, &sys);
    uint32_t n = 0;
    std::vector<XrViewConfigurationView> views{};
    if (XR_SUCCEEDED(r)) {
        r = xrEnumerateViewConfigurationViews(inst, sys, XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, 0, &n, nullptr);
        if (XR_SUCCEEDED(r) && n > 0) {
            views.resize(n, {XR_TYPE_VIEW_CONFIGURATION_VIEW});
            r = xrEnumerateViewConfigurationViews(inst, sys, XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, n, &n, views.data());
        }
    }
    xrDestroyInstance(inst);
    if (XR_FAILED(r) || views.empty()) {
        note = "no headset view sizes (" + std::to_string((int)r) + ")";
        return false;
    }
    float scale = 1.0f;
    std::ifstream fw{dir / "re2_fw_config.txt"};
    std::string line{};
    while (std::getline(fw, line)) {
        if (line.rfind("VR_OpenXRResolutionScale=", 0) == 0) {
            scale = std::stof(line.substr(25));
        }
    }
    // same rounding as REFramework (OpenXR::get_width/height: (uint32_t)(recommended * scale))
    w = (uint32_t)((float)views[0].recommendedImageRectWidth * scale);
    h = (uint32_t)((float)views[0].recommendedImageRectHeight * scale);
    note = std::to_string(views[0].recommendedImageRectWidth) + "x" + std::to_string(views[0].recommendedImageRectHeight) +
        " recommended, Resolution " + std::to_string(scale);
    return w > 0 && h > 0;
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

    // The game draws at NormalWindowResolution: make it the eye size (else it draws in a corner of the eye image)
    uint32_t w = 0, h = 0;
    std::string note{};
    if (query_eye_size(dir, w, h, note)) {
        char res[96]{};
        sprintf_s(res, "(%u.000000,%u.000000)", w, h);
        const auto rp = text.find("NormalWindowResolution=");
        if (rp != std::string::npos) {
            const auto re = text.find_first_of("\r\n", rp);
            const auto old_res = text.substr(rp + 23, (re == std::string::npos ? text.size() : re) - (rp + 23));
            text.replace(rp + 23, old_res.size(), res);
            msg += "; EYESIZE NormalWindowResolution " + old_res + " -> " + res + " (" + note + ")";
        } else {
            msg += "; EYESIZE no NormalWindowResolution line";
        }
    } else {
        msg += "; EYESIZE runtime not asked (" + note + "): NormalWindowResolution left as it is";
    }

    std::ofstream out{cfg, std::ios::binary | std::ios::trunc};
    out << text;
    startup_log() = msg + "; " + move_reframework_menu_key(dir);
}
}
