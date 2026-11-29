#pragma once

// SF6VR mod menu, build 1 (standards STANDARDS.md "Phase 1: build 1", "Mod menu standard").
// Opens with both thumbsticks held 0.5 s on an Xbox pad, or Insert. While open (and until every button and key is let go
// after closing) the game gets an idle pad and no keys. Rows: Recenter, Resolution (next launch), HUD mode, HUD placement,
// Mod Menu placement, version. Every change saves at once to reframework\data\sf6vr.ini.
// The menu is an ImGui window drawn into REFramework's ImGui render target; D3D12Component copies that window into its own
// OpenXR quad layer, fixed in the room where the menu was opened (after Pragmata VR's menu, Steve's own code).

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <mutex>
#include <string>

#include <Windows.h>
#include <Xinput.h>

#include <imgui.h>
#include <spdlog/spdlog.h>
#include <utility/Module.hpp>

#include "SF6Smooth.hpp"

namespace sf6vr {
inline constexpr const char* VERSION = "SF6 VR build 12";

struct Settings {
    int resolution_pct{100};        // next launch; 100 = the size OpenXR recommends
    int hud_mode{0};                // 0 Fixed, 1 Follows head
    int smooth_motion{1};
    int win_filter{0};
    int full_textures{1};
    float world_scale{1.0f};        // Fighter size (build 12): 2.0 = fighters look twice as big (eye distance and head motion halved)           // 1 Full: texture streaming off and no mip cut (build 11), 0 Game: the game's own streaming              // 0 Off, 1 On: the game's gray brush filter on the result screen after a win (build 11)           // 0 Off, 1 Predict, 2 Blend: fights tick at the headset rate with in-between poses (SF6Smooth.hpp)
    float hud_size{1.0f}, hud_x{0.0f}, hud_y{0.0f}, hud_dist{1.0f}; // 1 m = praydog's 2D UI distance
    float menu_size{1.0f}, menu_x{0.0f}, menu_y{-0.15f}, menu_dist{1.6f};

    static std::filesystem::path path() {
        const auto exe = utility::get_module_path(utility::get_executable());
        return std::filesystem::path{exe.value_or("")}.parent_path() / "reframework" / "data" / "sf6vr.ini";
    }

    void load() {
        std::ifstream in{path()};
        std::string line{};
        std::map<std::string, std::string> kv{};
        while (std::getline(in, line)) {
            const auto eq = line.find('=');
            if (eq != std::string::npos) {
                kv[line.substr(0, eq)] = line.substr(eq + 1);
            }
        }
        auto f = [&](const char* k, float& v) { if (kv.count(k)) v = std::stof(kv[k]); };
        auto i = [&](const char* k, int& v) { if (kv.count(k)) v = std::stoi(kv[k]); };
        i("resolution_pct", resolution_pct); i("hud_mode", hud_mode); i("smooth_motion", smooth_motion); i("win_filter", win_filter); i("full_textures", full_textures); f("world_scale", world_scale);
        f("hud_size", hud_size); f("hud_x", hud_x); f("hud_y", hud_y); f("hud_dist", hud_dist);
        f("menu_size", menu_size); f("menu_x", menu_x); f("menu_y", menu_y); f("menu_dist", menu_dist);
    }

    void save() const {
        std::error_code ec{};
        std::filesystem::create_directories(path().parent_path(), ec);
        std::ofstream out{path(), std::ios::trunc};
        out << "resolution_pct=" << resolution_pct << "\nhud_mode=" << hud_mode << "\nwin_filter=" << win_filter
            << "\nhud_size=" << hud_size << "\nhud_x=" << hud_x << "\nhud_y=" << hud_y << "\nhud_dist=" << hud_dist
            << "\nmenu_size=" << menu_size << "\nmenu_x=" << menu_x << "\nmenu_y=" << menu_y << "\nmenu_dist=" << menu_dist << "\n";
    }
};

// Head pose in stage space (meters, OpenXR conventions: -Z forward, +Y up)
struct Pose {
    float px{}, py{}, pz{};
    float qx{}, qy{}, qz{}, qw{1.0f};
};

struct Menu {
    static Menu& get() {
        static Menu m{};
        return m;
    }

    Settings s{};
    std::atomic<bool> open{false};
    std::atomic<bool> block_input{false};
    std::atomic<bool> picture_steady{false};
    std::string notice{}; // shown in red at the top of the menu (for example: restart once)
    // Snapshot row: the menu closes, 3 s later both eyes are saved (reframework\data\snapshots, PNG and JPG)
    std::chrono::steady_clock::time_point snapshot_at{};
    bool snapshot_pending{false};
    std::function<void()> take_snapshot{}; // set by VR // Virtual Desktop: draw the menu into the eye images instead of a quad // open, or closed but a key or button is still held
    int tab{0};
    int row{0};
    int resolution_now{100}; // what this launch uses
    std::mutex mtx{};

    // anchor of the menu and the HUD in the room (yaw only), set on open / recenter
    Pose menu_anchor{}, hud_anchor{};
    bool anchors_set{false};
    std::function<Pose()> get_head{};          // set by VR
    std::function<void()> do_recenter{};        // set by VR
    std::function<void(int)> apply_resolution{}; // set by VR: next launch

    // ImGui window rectangle in the ImGui render target, read by D3D12Component
    std::atomic<float> rect_x{0}, rect_y{0}, rect_w{0}, rect_h{0};

    // ---- input ----
    using XInputGetStateFn = DWORD(WINAPI*)(DWORD, XINPUT_STATE*);
    XInputGetStateFn xinput_original{nullptr};
    std::atomic<uint64_t> game_xinput_calls{0}, game_xinput_blocked{0};
    std::chrono::steady_clock::time_point started{std::chrono::steady_clock::now()};
    bool reported_xinput{false};
    WORD prev_buttons{0};
    std::chrono::steady_clock::time_point sticks_since{}, repeat_at{};
    bool sticks_held{false}, sticks_fired{false};
    std::array<bool, 256> prev_keys{};
    std::chrono::steady_clock::time_point next_slot_scan{};
    std::array<bool, 4> slot_connected{};

    void apply_smooth() {
        s.smooth_motion = std::clamp(s.smooth_motion, 0, 2);
        Smooth::get().enabled = (s.smooth_motion != 0);
        Smooth::get().mode = s.smooth_motion == 2 ? 2 : 1;
    }

    void init() {
        s.load();
        resolution_now = s.resolution_pct;
        apply_smooth();
        spdlog::info("[SF6VR] MENU settings loaded from {}: resolution {}%, HUD {}, smooth motion {}", Settings::path().string(), s.resolution_pct, s.hud_mode == 0 ? "Fixed" : "Follows head", s.smooth_motion == 0 ? "off" : s.smooth_motion == 2 ? "Blend" : "Predict");
    }

    void changed(const char* what) {
        s.save();
        spdlog::info("[SF6VR] MENU {} changed, saved", what);
    }

    void place_anchors() {
        if (!get_head) {
            return;
        }
        const auto h = get_head();
        // keep yaw only
        const float yaw = std::atan2(2.0f * (h.qw * h.qy + h.qx * h.qz), 1.0f - 2.0f * (h.qy * h.qy + h.qx * h.qx));
        Pose a{};
        a.px = h.px; a.py = h.py; a.pz = h.pz;
        a.qy = std::sin(yaw * 0.5f); a.qw = std::cos(yaw * 0.5f);
        menu_anchor = a;
        hud_anchor = a;
        anchors_set = true;
        spdlog::info("[SF6VR] RECENTER menu and HUD placed at head ({:.2f}, {:.2f}, {:.2f}), yaw {:.1f} deg", h.px, h.py, h.pz, yaw * 57.2958f);
    }

    void recenter(const char* why) {
        if (do_recenter) {
            do_recenter();
        }
        place_anchors();
        spdlog::info("[SF6VR] RECENTER ({})", why);
    }

    void set_open(bool o, const char* how) {
        if (open.load() == o) {
            return;
        }
        if (o) {
            place_anchors(); // opens where the player is looking
        }
        open = o;
        block_input = true;
        spdlog::info("[SF6VR] MENU {} ({})", o ? "opened" : "closed", how);
    }

    // Pose of a panel: anchor + forward * dist + right * x + up * y, facing the anchor.
    static Pose panel_pose(const Pose& a, float x, float y, float dist) {
        const float yaw = 2.0f * std::atan2(a.qy, a.qw);
        const float fx = -std::sin(yaw), fz = -std::cos(yaw); // forward (-Z rotated)
        const float rx = std::cos(yaw), rz = -std::sin(yaw);  // right (+X rotated)
        Pose p = a;
        p.px = a.px + fx * dist + rx * x;
        p.py = a.py + y;
        p.pz = a.pz + fz * dist + rz * x;
        return p;
    }

    // ---- rows ----
    enum RowKind { Button, Choice, Value };
    struct Row {
        const char* label;
        RowKind kind;
        std::function<std::string()> value;
        std::function<void(int)> change; // -1 / +1 (Button: +1 = press)
        std::function<std::string()> help;
    };

    static std::string pct(float v) { return std::to_string((int)std::lround(v * 100.0f)) + "%"; }
    static std::string cm(float v) { return std::to_string((int)std::lround(v * 100.0f)) + " cm"; }
    static std::string m2(float v) { char b[32]; snprintf(b, sizeof(b), "%.1f m", v); return b; }

    std::vector<Row> rows_for(int t) {
        std::vector<Row> r{};
        auto value_row = [&](const char* label, float& v, float step, float lo, float hi, std::function<std::string(float)> fmt, const char* what, const char* help) {
            r.push_back({label, Value, [&v, fmt]() { return fmt(v); },
                [this, &v, step, lo, hi, what](int d) { v = std::clamp(v + step * d, lo, hi); changed(what); },
                [help]() { return std::string{help}; }});
        };
        if (t == 0) { // GENERAL
            r.push_back({"Recenter", Button, []() { return std::string{"Press A"}; }, [this](int) { recenter("menu"); },
                []() { return std::string{"Puts the view, the HUD and this menu back in front of you. The headset's own recenter does the same."}; }});
            r.push_back({"Resolution", Value, [this]() { return std::to_string(s.resolution_pct) + "%"; },
                [this](int d) { s.resolution_pct = std::clamp((int)std::lround(s.resolution_pct / 5.0) * 5 + 5 * d, 50, 200); if (apply_resolution) apply_resolution(s.resolution_pct); changed("resolution"); },
                [this]() { return "Picture sharpness per eye, in percent of the size your headset asks for. Applies on the next launch. Running now: " +
                    std::to_string(resolution_now) + "%. Next launch: " + std::to_string(s.resolution_pct) + "%. Higher costs frame rate."; }});
            r.push_back({"Snapshot", Button, []() { return std::string{"Press A"}; },
                [this](int) {
                    snapshot_pending = true;
                    snapshot_at = std::chrono::steady_clock::now() + std::chrono::seconds(3);
                    set_open(false, "Snapshot: both eyes in 3 s");
                },
                []() { return std::string{"Closes this menu and saves what both eyes see 3 seconds later, so you can show it to the mod's author. Files go to reframework\\data\\snapshots in the game folder."}; }});
            r.push_back({"Smooth motion", Choice, [this]() { return std::string{s.smooth_motion == 0 ? "Off" : s.smooth_motion == 2 ? "Blend" : "Predict"}; },
                [this](int d) { s.smooth_motion = ((s.smooth_motion + (d < 0 ? 2 : 1)) % 3); apply_smooth(); changed("smooth motion"); },
                [this]() { return std::string{s.smooth_motion == 0 ?
                    "Off: the fighters move 60 times a second, so at 72 or 90 Hz some of their frames are shown twice, which can look like a stutter." :
                    s.smooth_motion == 2 ?
                    "Blend: the fighters are drawn between their last two animation frames at the exact moment each picture is shown. Perfectly even, but the fighters appear one fight frame (17 ms) late. The fight itself is not delayed." :
                    "Predict: the fighters are drawn where their motion is heading at the exact moment each picture is shown. No delay; can overshoot a tiny bit when a move changes direction. The fight itself still runs at its normal 60 frames a second."}; }});
            value_row("Fighter size", s.world_scale, 0.1f, 0.3f, 4.0f, pct, "fighter size",
                "How big the fighters and the stage look to you. 100% is life size. Higher makes everything bigger, like standing among giants; lower makes a tabletop arena. It changes the distance between your eyes in the game, so it is comfortable at any size.");
            r.push_back({"Screen filter", Choice, [this]() { return std::string{s.win_filter == 0 ? "Off" : "On"}; },
                [this](int) { s.win_filter = 1 - s.win_filter; changed("screen filter"); },
                [this]() { return std::string{s.win_filter == 0 ?
                    "Off: the game's full-screen paint filter (the gray brush strokes and hex pattern after you win) is never drawn. It is painted on the screen, so in VR it looked glued to your face." :
                    "On: the game's full-screen paint filter is drawn as on a monitor (the gray brush strokes after you win)."}; }});
            r.push_back({"Textures", Choice, [this]() { return std::string{s.full_textures == 1 ? "Full" : "Game"}; },
                [this](int) { s.full_textures = 1 - s.full_textures; changed("textures"); },
                [this]() { return std::string{s.full_textures == 1 ?
                    "Full: every texture loads at full size instead of the game choosing smaller ones for things it thinks are far away. Uses more video memory; loads take a moment longer. Applies to the next stage you load." :
                    "Game: the game decides how sharp each texture is, as on a monitor. Applies to the next stage you load."}; }});
            r.push_back({"HUD", Choice, [this]() { return std::string{s.hud_mode == 0 ? "Fixed" : "Follows head"}; },
                [this](int) { s.hud_mode = 1 - s.hud_mode; changed("HUD mode"); },
                [this]() { return std::string{s.hud_mode == 0 ? "Fixed: the health bars and timer stay in place in the room, in front of where you recentered." :
                    "Follows head: the health bars and timer move with your head."}; }});
        } else if (t == 1) { // HUD
            value_row("HUD size", s.hud_size, 0.05f, 0.3f, 3.0f, pct, "HUD size", "How big the HUD panel is.");
            value_row("HUD left / right", s.hud_x, 0.05f, -2.0f, 2.0f, cm, "HUD horizontal", "Moves the HUD panel left or right.");
            value_row("HUD up / down", s.hud_y, 0.05f, -2.0f, 2.0f, cm, "HUD vertical", "Moves the HUD panel up or down.");
            value_row("HUD distance", s.hud_dist, 0.1f, 0.5f, 10.0f, m2, "HUD distance", "How far away the HUD panel is.");
        } else { // MOD MENU
            value_row("Menu size", s.menu_size, 0.05f, 0.5f, 2.0f, pct, "menu size", "How big this menu is. Moving the menu never moves the HUD.");
            value_row("Menu left / right", s.menu_x, 0.05f, -2.0f, 2.0f, cm, "menu horizontal", "Moves this menu left or right.");
            value_row("Menu up / down", s.menu_y, 0.05f, -2.0f, 2.0f, cm, "menu vertical", "Moves this menu up or down.");
            value_row("Menu distance", s.menu_dist, 0.1f, 0.5f, 5.0f, m2, "menu distance", "How far away this menu is.");
        }
        return r;
    }

    static constexpr std::array<const char*, 3> TABS{"GENERAL", "HUD", "MOD MENU"};

    // ---- input, called once per game tick from the main thread ----
    void poll() {
        const auto now = std::chrono::steady_clock::now();
        if (!reported_xinput && now - started > std::chrono::seconds(60)) {
            reported_xinput = true;
            spdlog::info("[SF6VR] MENU the game read the pad through XInputGetState {} times in the first minute{}", game_xinput_calls.load(),
                game_xinput_calls.load() == 0 ? " (it reads the pad another way: menu presses may also reach the game)" : "");
        }

        // keyboard (GetAsyncKeyState: works whatever way the game reads keys)
        auto key = [&](int vk) {
            const bool down = (GetAsyncKeyState(vk) & 0x8000) != 0 && GetForegroundWindow() != nullptr;
            const bool pressed = down && !prev_keys[vk];
            prev_keys[vk] = down;
            return pressed;
        };
        const bool k_toggle = key(VK_INSERT);
        const bool k_up = key(VK_UP), k_down = key(VK_DOWN), k_left = key(VK_LEFT), k_right = key(VK_RIGHT);
        const bool k_enter = key(VK_RETURN), k_esc = key(VK_ESCAPE), k_back = key(VK_BACK), k_pgup = key(VK_PRIOR), k_pgdn = key(VK_NEXT);

        // pad: connected slots every tick, empty ones once a second (standards "CPU hygiene")
        WORD buttons = 0;
        float lx = 0, ly = 0;
        if (xinput_original != nullptr) {
            const bool scan = now >= next_slot_scan;
            if (scan) {
                next_slot_scan = now + std::chrono::seconds(1);
            }
            for (DWORD i = 0; i < 4; ++i) {
                if (!slot_connected[i] && !scan) {
                    continue;
                }
                XINPUT_STATE st{};
                slot_connected[i] = xinput_original(i, &st) == ERROR_SUCCESS;
                if (slot_connected[i]) {
                    buttons |= st.Gamepad.wButtons;
                    if (std::abs(st.Gamepad.sThumbLY) > std::abs((int)(ly * 32767))) ly = st.Gamepad.sThumbLY / 32767.0f;
                    if (std::abs(st.Gamepad.sThumbLX) > std::abs((int)(lx * 32767))) lx = st.Gamepad.sThumbLX / 32767.0f;
                }
            }
        }
        const WORD pressed = buttons & ~prev_buttons;
        prev_buttons = buttons;

        if (snapshot_pending && now >= snapshot_at) {
            snapshot_pending = false;
            if (take_snapshot) {
                take_snapshot();
            }
        }

        // both sticks held 0.5 s toggles
        const bool sticks = (buttons & XINPUT_GAMEPAD_LEFT_THUMB) && (buttons & XINPUT_GAMEPAD_RIGHT_THUMB);
        if (sticks && !sticks_held) {
            sticks_held = true;
            sticks_fired = false;
            sticks_since = now;
        } else if (!sticks) {
            sticks_held = false;
        }
        if (sticks_held && !sticks_fired && now - sticks_since >= std::chrono::milliseconds(500)) {
            sticks_fired = true;
            set_open(!open.load(), "both sticks held 0.5 s");
        }
        if (k_toggle) {
            set_open(!open.load(), "Insert");
        }

        if (open.load()) {
            // repeat for held d-pad / stick after 0.4 s, every 0.12 s
            int dir_y = 0, dir_x = 0;
            const bool up = (pressed & XINPUT_GAMEPAD_DPAD_UP) || k_up, down = (pressed & XINPUT_GAMEPAD_DPAD_DOWN) || k_down;
            const bool left = (pressed & XINPUT_GAMEPAD_DPAD_LEFT) || k_left, right = (pressed & XINPUT_GAMEPAD_DPAD_RIGHT) || k_right;
            if (up || down || left || right) {
                repeat_at = now + std::chrono::milliseconds(400);
                dir_y = up ? -1 : (down ? 1 : 0);
                dir_x = left ? -1 : (right ? 1 : 0);
            } else if (now >= repeat_at) {
                const bool h_up = (buttons & XINPUT_GAMEPAD_DPAD_UP) || ly > 0.6f, h_down = (buttons & XINPUT_GAMEPAD_DPAD_DOWN) || ly < -0.6f;
                const bool h_left = (buttons & XINPUT_GAMEPAD_DPAD_LEFT) || lx < -0.6f, h_right = (buttons & XINPUT_GAMEPAD_DPAD_RIGHT) || lx > 0.6f;
                if (h_up || h_down || h_left || h_right) {
                    repeat_at = now + std::chrono::milliseconds(120);
                    dir_y = h_up ? -1 : (h_down ? 1 : 0);
                    dir_x = h_left ? -1 : (h_right ? 1 : 0);
                }
            }

            std::scoped_lock _{mtx};
            if ((pressed & XINPUT_GAMEPAD_RIGHT_SHOULDER) || k_pgdn) { tab = (tab + 1) % (int)TABS.size(); row = 0; }
            if ((pressed & XINPUT_GAMEPAD_LEFT_SHOULDER) || k_pgup) { tab = (tab + (int)TABS.size() - 1) % (int)TABS.size(); row = 0; }
            auto rows = rows_for(tab);
            row = std::clamp(row + dir_y, 0, (int)rows.size() - 1);
            auto& r = rows[row];
            if (dir_x != 0 && r.kind != Button) {
                r.change(dir_x);
            }
            if ((pressed & XINPUT_GAMEPAD_A) || k_enter) {
                r.change(1);
            }
            if ((pressed & XINPUT_GAMEPAD_B) || k_esc || k_back) {
                set_open(false, (pressed & XINPUT_GAMEPAD_B) ? "B" : "Esc");
            }
        }

        // nothing reaches the game until every button and key is up after closing
        if (!open.load() && block_input.load()) {
            bool any_key = false;
            for (int vk : {VK_INSERT, VK_ESCAPE, VK_BACK, VK_RETURN, VK_UP, VK_DOWN, VK_LEFT, VK_RIGHT, VK_PRIOR, VK_NEXT}) {
                any_key = any_key || (GetAsyncKeyState(vk) & 0x8000) != 0;
            }
            if (buttons == 0 && !any_key) {
                block_input = false;
            }
        }
    }

    // ---- drawing (ImGui frame) ----
    void draw() {
        if (!open.load()) {
            rect_w = 0;
            return;
        }
        std::scoped_lock _{mtx};
        const float W = 760.0f, H = 560.0f;
        ImGui::SetNextWindowPos(ImVec2{20.0f, 20.0f}, ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2{W, H}, ImGuiCond_Always);
        ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4{0.07f, 0.06f, 0.10f, 0.96f});
        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4{0.95f, 0.15f, 0.65f, 1.0f});
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 3.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_Alpha, 1.0f);
        ImGui::Begin("##sf6vr_menu", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
            ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav);
        ImGui::SetWindowFontScale(1.6f);
        ImGui::TextColored(ImVec4{1.0f, 0.85f, 0.1f, 1.0f}, "STREET FIGHTER 6 VR");
        ImGui::SameLine(W - 230.0f);
        ImGui::TextDisabled("%s", VERSION);
        if (!notice.empty()) {
            ImGui::PushTextWrapPos(W - 20.0f);
            ImGui::TextColored(ImVec4{1.0f, 0.3f, 0.3f, 1.0f}, "%s", notice.c_str());
            ImGui::PopTextWrapPos();
        }
        ImGui::Separator();
        for (int i = 0; i < (int)TABS.size(); ++i) {
            if (i > 0) ImGui::SameLine(0.0f, 28.0f);
            if (i == tab) ImGui::TextColored(ImVec4{0.95f, 0.15f, 0.65f, 1.0f}, "[ %s ]", TABS[i]);
            else ImGui::TextDisabled("  %s  ", TABS[i]);
        }
        ImGui::Separator();
        ImGui::Spacing();
        auto rows = rows_for(tab);
        for (int i = 0; i < (int)rows.size(); ++i) {
            const bool sel = i == row;
            const auto v = rows[i].value();
            if (sel) ImGui::TextColored(ImVec4{1.0f, 0.85f, 0.1f, 1.0f}, "> %s", rows[i].label);
            else ImGui::Text("  %s", rows[i].label);
            ImGui::SameLine(W * 0.55f);
            if (sel && rows[i].kind != Button) ImGui::TextColored(ImVec4{1.0f, 0.85f, 0.1f, 1.0f}, "<  %s  >", v.c_str());
            else ImGui::Text("%s", v.c_str());
        }
        // explanation area
        ImGui::SetCursorPosY(H - 170.0f);
        ImGui::Separator();
        ImGui::PushTextWrapPos(W - 20.0f);
        if (!rows.empty()) ImGui::TextWrapped("%s", rows[row].help().c_str());
        ImGui::PopTextWrapPos();
        ImGui::SetCursorPosY(H - 44.0f);
        ImGui::TextDisabled("D-pad: move / change    A: select    B: close    LB / RB: tabs");
        const auto pos = ImGui::GetWindowPos();
        const auto size = ImGui::GetWindowSize();
        rect_x = pos.x; rect_y = pos.y; rect_w = size.x; rect_h = size.y;
        ImGui::End();
        ImGui::PopStyleVar(3);
        ImGui::PopStyleColor(2);
    }
};

// XInputGetState hook: the game gets an idle pad while the menu blocks input
inline DWORD WINAPI xinput_get_state_hook(DWORD index, XINPUT_STATE* state) {
    auto& m = Menu::get();
    const auto r = m.xinput_original != nullptr ? m.xinput_original(index, state) : ERROR_DEVICE_NOT_CONNECTED;
    ++m.game_xinput_calls;
    if (r == ERROR_SUCCESS && state != nullptr && m.block_input.load()) {
        ++m.game_xinput_blocked;
        const auto packet = state->dwPacketNumber;
        *state = XINPUT_STATE{};
        state->dwPacketNumber = packet;
    }
    return r;
}
}
