#pragma once

// SF6VR mod menu, build 1 (standards STANDARDS.md "Phase 1: build 1", "Mod menu standard").
// Opens with both thumbsticks held 0.5 s on an Xbox pad, or Insert. While open (and until every button and key is let go
// after closing) the game gets an idle pad and no keys. Rows: Recenter, Resolution (next launch), HUD mode, HUD placement,
// Mod Menu placement, version. Every change saves at once to reframework\data\sf6vr.ini.
// The menu is an ImGui window drawn into REFramework's ImGui render target; D3D12Component copies that window into its own
// OpenXR quad layer, fixed in the room where the menu was opened (after Pragmata VR's menu, Steve's own code).

#include <algorithm>
#include "SF6MenuFont.hpp"
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <mutex>
#include <memory>
#include <unordered_map>
#include <vector>
#include <string>

#include <Windows.h>
#include <Xinput.h>
#include <mmsystem.h>
#pragma comment(lib, "winmm.lib")

#include <imgui.h>
#include <spdlog/spdlog.h>
#include <utility/Module.hpp>

#include "SF6Smooth.hpp"

namespace sf6vr {
inline constexpr const char* VERSION = "v1.0.3";

struct Settings {
    int resolution_pct{100};        // next launch; 100 = the size OpenXR recommends
    int hud_mode{0};                // 0 Fixed, 1 Follows head
    int smooth_motion{1};
    int win_filter{0};
    int full_textures{1};
    int picture{0};                 // build 17: 0 Auto (by runtime), 1 Steady (drawn into the eye images), 2 Panel (own quad layer)
    int light_shafts{0};            // build 25: 0 hide the game's light shafts in VR (screen-space sun rays, gym glare), 1 show
    int fight_catchup{1};           // build 25: 1 Catch up (two fight frames on a tick when the game ticks below 60), 0 Off
    int world_pacing{1};            // v1.0.2: 1 Headset rate (outside fights the game ticks at the headset rate, no repeats), 0 build 1 pacing everywhere
    int wt_battle_limit{0};         // v1.0.2: 0 Off (the game's "Limit World Tour Battles to 30 FPS" held off), 1 the game's own setting
    int screen_shake{0};            // build 16: 0 Off (the game's Screen Shake option held off), 1 On
    int letterbox{0};               // build 15: 0 Off (the intro's black bars removed), 1 On
    int click_volume{1};            // build 15: menu click sounds 0 Off, 1 Low, 2 Medium, 3 High
    int fight_camera{0};            // 0 Follow (the game camera as is), 1 Steady (build 14: ignores small pans and zooms)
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
        i("resolution_pct", resolution_pct); i("hud_mode", hud_mode); i("smooth_motion", smooth_motion); i("win_filter", win_filter); i("fight_camera", fight_camera); i("click_volume", click_volume); i("letterbox", letterbox); i("screen_shake", screen_shake); i("world_pacing", world_pacing); i("fight_catchup", fight_catchup); i("light_shafts", light_shafts); i("wt_battle_limit", wt_battle_limit); i("picture", picture); f("world_scale", world_scale);
        f("hud_size", hud_size); f("hud_x", hud_x); f("hud_y", hud_y); f("hud_dist", hud_dist);
        f("menu_size", menu_size); f("menu_x", menu_x); f("menu_y", menu_y); f("menu_dist", menu_dist);
    }

    void save() const {
        std::error_code ec{};
        std::filesystem::create_directories(path().parent_path(), ec);
        std::ofstream out{path(), std::ios::trunc};
        out << "resolution_pct=" << resolution_pct << "\nhud_mode=" << hud_mode << "\nwin_filter=" << win_filter << "\nfight_camera=" << fight_camera << "\nclick_volume=" << click_volume << "\nletterbox=" << letterbox << "\nscreen_shake=" << screen_shake << "\nworld_pacing=" << world_pacing << "\nfight_catchup=" << fight_catchup << "\nlight_shafts=" << light_shafts << "\nwt_battle_limit=" << wt_battle_limit << "\npicture=" << picture << "\nsmooth_motion=" << smooth_motion << "\nworld_scale=" << world_scale
            << "\nhud_size=" << hud_size << "\nhud_x=" << hud_x << "\nhud_y=" << hud_y << "\nhud_dist=" << hud_dist
            << "\nmenu_size=" << menu_size << "\nmenu_x=" << menu_x << "\nmenu_y=" << menu_y << "\nmenu_dist=" << menu_dist << "\n";
    }
};

// Head pose in stage space (meters, OpenXR conventions: -Z forward, +Y up)
struct Pose {
    float px{}, py{}, pz{};
    float qx{}, qy{}, qz{}, qw{1.0f};
};

// Build 15: menu click sounds, generated as small WAV tones (not the game's audio, not Beep()) and played with PlaySound.
// Same method as PragmataVR's menu. One cached image per tone and level, never freed (PlaySound reads it asynchronously).
enum class Click { Move, Change, Tab, Open, Close, Refused };
inline void play_click(Click c, int level) {
    if (level <= 0) {
        return;
    }
    static std::mutex mtx{};
    static std::unordered_map<int, std::unique_ptr<std::vector<uint8_t>>> cache{};
    std::scoped_lock _{mtx};
    const int key = (int)c * 10 + level;
    auto it = cache.find(key);
    if (it == cache.end()) {
        struct T { float f0, f1; uint32_t ms; };
        static const T tones[] = {{1500.0f, 1500.0f, 22}, {1900.0f, 1900.0f, 28}, {1100.0f, 1400.0f, 40},
                                  {900.0f, 1600.0f, 70}, {1300.0f, 700.0f, 70}, {230.0f, 200.0f, 140}};
        const T t = tones[(int)c];
        static const float amp_for_level[] = {0.0f, 0.06f, 0.12f, 0.25f};
        constexpr uint32_t rate = 44100;
        const uint32_t n = rate * t.ms / 1000u, fade = rate * 4u / 1000u, bytes = n * 2u;
        auto w = std::make_unique<std::vector<uint8_t>>();
        auto& v = *w;
        const auto put32 = [&](uint32_t x) { for (int i = 0; i < 4; ++i) v.push_back((uint8_t)(x >> (8 * i))); };
        const auto put16 = [&](uint16_t x) { v.push_back((uint8_t)x); v.push_back((uint8_t)(x >> 8)); };
        const auto tag = [&](const char* q) { v.insert(v.end(), q, q + 4); };
        tag("RIFF"); put32(36 + bytes); tag("WAVE");
        tag("fmt "); put32(16); put16(1); put16(1); put32(rate); put32(rate * 2); put16(2); put16(16);
        tag("data"); put32(bytes);
        float phase = 0.0f;
        for (uint32_t i = 0; i < n; ++i) {
            const float k = (float)i / (float)n;
            const float f = t.f0 + (t.f1 - t.f0) * k; // a short sweep for open, close and refused
            phase += 6.2831853f * f / (float)rate;
            float env = 1.0f;
            if (i < fade) env = (float)i / (float)fade;
            else if (n - i < fade) env = (float)(n - i) / (float)fade;
            put16((uint16_t)(int16_t)(std::sin(phase) * 32767.0f * amp_for_level[std::clamp(level, 0, 3)] * env));
        }
        it = cache.emplace(key, std::move(w)).first;
    }
    PlaySoundA((LPCSTR)it->second->data(), nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
}

struct Menu {
    static Menu& get() {
        static Menu m{};
        return m;
    }

    Settings s{};
    std::atomic<bool> open{false};
    std::atomic<bool> block_input{false};
    std::atomic<bool> picture_steady{false};
    std::atomic<bool> picture_auto_steady{false};
    std::atomic<int> preset_request{0}; // build 18: 1 = load VR baseline, 2 = load best VR performance (run in VR.cpp, game thread)
    int armed_preset{0};                 // first press arms, second press on the same row runs it // what Auto picked from the runtime at VR start
    void apply_picture() {
        s.picture = std::clamp(s.picture, 0, 2);
        picture_steady = s.picture == 0 ? picture_auto_steady.load() : (s.picture == 1);
        spdlog::info("[SF6VR] PICTURE {}: menu {}", s.picture == 0 ? "Auto" : s.picture == 1 ? "Steady" : "Panel",
            picture_steady.load() ? "drawn into the eye images" : "on its own quad layer");
    }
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
        apply_picture(); // v1.0.1: a saved Steady or Panel was ignored until changed (settings load after the VR start pick)
        spdlog::info("[SF6VR] VERSION SF6 VR {}", VERSION);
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
        play_click(o ? Click::Open : Click::Close, s.click_volume);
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
        auto choice = [&](const char* label, std::function<std::string()> v, std::function<void(int)> c, std::function<std::string()> h) {
            r.push_back({label, Choice, v, c, h});
        };
        if (t == 0) { // GENERAL
            r.push_back({"Recenter", Button, []() { return std::string{"Press A"}; }, [this](int) { recenter("menu"); },
                []() { return std::string{"Puts the view, the HUD and this menu back in front of you, at your head's height. Use it if the room looks too high or too low."}; }});
            value_row("Fighter size", s.world_scale, 0.1f, 0.3f, 4.0f, pct, "fighter size",
                "How big the fighters and the stage look to you. 100% is life size. Higher makes everything bigger; lower makes a tabletop arena. It changes the distance between your eyes in the game, so it is comfortable at any size.");
            choice("Fight camera", [this]() { return std::string{s.fight_camera == 1 ? "Steady" : "Follow"}; },
                [this](int) { s.fight_camera = 1 - s.fight_camera; changed("fight camera"); },
                [this]() { return std::string{s.fight_camera == 1 ?
                    "Steady: your view stays put while the fight camera pans or zooms a little, and only follows bigger moves. Camera cuts still happen at once." :
                    "Follow: your view moves with the game's fight camera, as on a monitor."}; });
            choice("Smooth motion", [this]() { return std::string{s.smooth_motion == 0 ? "Off" : s.smooth_motion == 2 ? "Blend" : "Predict"}; },
                [this](int d) { s.smooth_motion = ((s.smooth_motion + (d < 0 ? 2 : 1)) % 3); apply_smooth(); changed("smooth motion"); },
                [this]() { return std::string{s.smooth_motion == 0 ?
                    "Off: the fighters move 60 times a second, so at 72 or 90 Hz some of their frames are shown twice, which can look like a stutter." :
                    s.smooth_motion == 2 ?
                    "Blend: the fighters are drawn between their last two animation frames at the moment each picture is shown. Perfectly even, but the fighters appear 17 ms late. The fight itself is not delayed." :
                    "Predict: the fighters are drawn where their motion is heading at the moment each picture is shown. No delay; can overshoot a tiny bit when a move changes direction. The fight itself still runs at its normal 60 frames a second."}; });
            choice("Outside fights", [this]() { return std::string{s.world_pacing == 1 ? "Headset rate" : "60 a second"}; },
                [this](int) { s.world_pacing = 1 - s.world_pacing; changed("outside fights"); },
                [this]() { return std::string{s.world_pacing == 1 ?
                    "Headset rate: in World Tour and the menus the game runs at your headset's rate, so walking and the camera are smooth and it costs less. Fights keep their own 60 a second." :
                    "60 a second: the game runs 60 times a second everywhere and some pictures are shown twice (the v1.0 behaviour). Slower in World Tour."}; });
            choice("Slow fights", [this]() { return std::string{s.fight_catchup == 1 ? "Catch up" : "Off"}; },
                [this](int) { s.fight_catchup = 1 - s.fight_catchup; changed("slow fights"); },
                [this]() { return std::string{s.fight_catchup == 1 ?
                    "Catch up: when the game can't keep up 60 frames a second (World Tour street fights in a busy area), the fight runs two of its frames on one picture now and then, so it keeps its normal speed. Motion is less smooth there." :
                    "Off: the fight runs one frame per game frame, so when the game drops below 60 the fight plays in slow motion (the v1.0.2 behaviour)."}; });
        } else if (t == 1) { // GRAPHICS
            r.push_back({"Resolution", Value, [this]() { return std::to_string(s.resolution_pct) + "%"; },
                [this](int d) { s.resolution_pct = std::clamp((int)std::lround(s.resolution_pct / 5.0) * 5 + 5 * d, 50, 200); if (apply_resolution) apply_resolution(s.resolution_pct); changed("resolution"); },
                [this]() { return "Picture sharpness per eye, in percent of the size your headset asks for. Applies on the next launch. Running now: " +
                    std::to_string(resolution_now) + "%. Next launch: " + std::to_string(s.resolution_pct) + "%. Higher costs frame rate."; }});
            choice("Screen filter", [this]() { return std::string{s.win_filter == 0 ? "Off" : "On"}; },
                [this](int) { s.win_filter = 1 - s.win_filter; changed("screen filter"); },
                [this]() { return std::string{s.win_filter == 0 ?
                    "Off: the game's full-screen paint filter (the gray brush strokes and hex pattern after you win) is never drawn. It is painted on the screen, so in VR it looked glued to your face." :
                    "On: the game's full-screen paint filter is drawn as on a monitor (the gray brush strokes after you win)."}; });
            choice("Screen shake", [this]() { return std::string{s.screen_shake == 0 ? "Off" : "On"}; },
                [this](int) { s.screen_shake = 1 - s.screen_shake; changed("screen shake"); },
                [this]() { return std::string{s.screen_shake == 0 ?
                    "Off: big hits do not shake the view. This sets the game's own Screen Shake option to Off." :
                    "On: big hits shake the view, as on a monitor. This sets the game's own Screen Shake option to On."}; });
            choice("World Tour fights 30 FPS", [this]() { return std::string{s.wt_battle_limit == 0 ? "Off" : "Game setting"}; },
                [this](int) { s.wt_battle_limit = 1 - s.wt_battle_limit; changed("world tour fights 30 fps"); },
                [this]() { return std::string{s.wt_battle_limit == 0 ?
                    "Off: street fights in World Tour run at full speed. This holds the game's own \"Limit World Tour Battles to 30 FPS\" option off." :
                    "Game setting: the game's own \"Limit World Tour Battles to 30 FPS\" option is left as you set it."}; });
            choice("Letterbox", [this]() { return std::string{s.letterbox == 0 ? "Off" : "On"}; },
                [this](int) { s.letterbox = 1 - s.letterbox; changed("letterbox"); },
                [this]() { return std::string{s.letterbox == 0 ?
                    "Off: no black bars at the top and bottom while the fighters walk in before a fight." :
                    "On: the game's black cinema bars during the walk-in before a fight, as on a monitor."}; });
            choice("Picture", [this]() { static const char* n[] = {"Auto", "Steady", "Panel"}; return std::string{n[std::clamp(s.picture, 0, 2)]} +
                    (s.picture == 0 ? (picture_auto_steady.load() ? " (Steady)" : " (Panel)") : ""); },
                [this](int d) { s.picture = (s.picture + (d < 0 ? 2 : 1)) % 3; apply_picture(); changed("picture"); },
                [this]() { return std::string{s.picture == 0 ?
                    "Auto: picks for your headset software. Virtual Desktop gets Steady, SteamVR gets Panel." :
                    s.picture == 1 ? "Steady: this menu is drawn into the game picture. Works everywhere; can look a little softer." :
                    "Panel: this menu is its own layer in front of the game, sharpest, but some headset software shows it badly."}; });
            r.push_back({"Load VR baseline", Button, [this]() { return std::string{armed_preset == 1 ? "Press A again" : "Press A"}; },
                [this](int) { if (armed_preset == 1) { preset_request = 1; armed_preset = 0; notice.clear(); } else { armed_preset = 1; } },
                []() { return std::string{"Sets the game's graphics back to what this mod sets at first start: ambient occlusion, reflections, bloom, motion blur, depth of field, film grain, colour fringes and VSync off, Screen shake, Screen filter and Letterbox Off. Your quality settings and this mod's HUD and menu placement are not changed. Press A twice."}; }});
            r.push_back({"Load best VR performance", Button, [this]() { return std::string{armed_preset == 2 ? "Press A again" : "Press A"}; },
                [this](int) { if (armed_preset == 2) { preset_request = 2; armed_preset = 0; } else { armed_preset = 2; } },
                []() { return std::string{"Everything Load VR baseline does, plus shadows at their lowest and contact shadows off. On the lab PC this gained only about 2 percent: Resolution is the setting that matters most. Press A twice."}; }});
        } else if (t == 2) { // HUD
            choice("HUD", [this]() { return std::string{s.hud_mode == 0 ? "Fixed" : "Follows head"}; },
                [this](int) { s.hud_mode = 1 - s.hud_mode; changed("HUD mode"); },
                [this]() { return std::string{s.hud_mode == 0 ? "Fixed: the health bars and timer stay in place in the room, in front of where you recentered." :
                    "Follows head: the health bars and timer move with your head."}; });
            value_row("Size", s.hud_size, 0.05f, 0.3f, 3.0f, pct, "HUD size", "How big the HUD is.");
            value_row("Left / right", s.hud_x, 0.05f, -2.0f, 2.0f, cm, "HUD horizontal", "Moves the HUD left or right.");
            value_row("Up / down", s.hud_y, 0.05f, -2.0f, 2.0f, cm, "HUD vertical", "Moves the HUD up or down.");
            value_row("Distance", s.hud_dist, 0.1f, 0.5f, 10.0f, m2, "HUD distance", "How far away the HUD is.");
        } else if (t == 3) { // MOD MENU
            choice("Click volume", [this]() { static const char* n[] = {"Off", "Low", "Medium", "High"}; return std::string{n[std::clamp(s.click_volume, 0, 3)]}; },
                [this](int d) { s.click_volume = std::clamp(s.click_volume + (d < 0 ? -1 : 1), 0, 3); changed("click volume"); },
                []() { return std::string{"How loud this menu's clicks are. Off is silent."}; });
            value_row("Size", s.menu_size, 0.05f, 0.5f, 2.0f, pct, "menu size", "How big this menu is. Moving the menu never moves the HUD.");
            value_row("Left / right", s.menu_x, 0.05f, -2.0f, 2.0f, cm, "menu horizontal", "Moves this menu left or right.");
            value_row("Up / down", s.menu_y, 0.05f, -2.0f, 2.0f, cm, "menu vertical", "Moves this menu up or down.");
            value_row("Distance", s.menu_dist, 0.1f, 0.5f, 5.0f, m2, "menu distance", "How far away this menu is.");
        } else { // DEVELOPER
            r.push_back({"Snapshot", Button, []() { return std::string{"Press A"}; },
                [this](int) {
                    snapshot_pending = true;
                    snapshot_at = std::chrono::steady_clock::now() + std::chrono::seconds(3);
                    set_open(false, "Snapshot: both eyes in 3 s");
                },
                []() { return std::string{"For testing: closes this menu and saves what both eyes see 3 seconds later, so you can show it to the mod's author. Files go to reframework\\data\\snapshots in the game folder."}; }});
        }
        return r;
    }

    static constexpr std::array<const char*, 5> TABS{"GENERAL", "GRAPHICS", "HUD", "MOD MENU", "DEVELOPER"};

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
            const int vol = s.click_volume;
            if ((pressed & XINPUT_GAMEPAD_RIGHT_SHOULDER) || k_pgdn) { tab = (tab + 1) % (int)TABS.size(); row = 0; play_click(Click::Tab, vol); }
            if ((pressed & XINPUT_GAMEPAD_LEFT_SHOULDER) || k_pgup) { tab = (tab + (int)TABS.size() - 1) % (int)TABS.size(); row = 0; play_click(Click::Tab, vol); }
            auto rows = rows_for(tab);
            const int old_row = row;
            row = std::clamp(row + dir_y, 0, (int)rows.size() - 1);
            if (dir_y != 0) play_click(row != old_row ? Click::Move : Click::Refused, vol);
            auto& r = rows[row];
            if (dir_x != 0 && r.kind != Button) {
                const auto before = r.value();
                r.change(dir_x);
                play_click(r.value() != before ? Click::Change : Click::Refused, s.click_volume);
            }
            if ((pressed & XINPUT_GAMEPAD_A) || k_enter) {
                if (r.kind == Button) play_click(Click::Change, vol);
                const auto before = r.value();
                r.change(1);
                if (r.kind != Button) play_click(r.value() != before ? Click::Change : Click::Refused, s.click_volume);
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

    // lab "menunav n": 0 up, 1 down, 2 left, 3 right, 4 next tab, 5 A (RigB's keys and pad do not always reach the mod)
    void lab_nav(int n) {
        if (!open.load()) return;
        std::scoped_lock _{mtx};
        if (n == 4) { tab = (tab + 1) % (int)TABS.size(); row = 0; spdlog::info("[SF6LAB] menunav tab {}", TABS[tab]); return; }
        auto rows = rows_for(tab);
        if (rows.empty()) return;
        if (n == 0 || n == 1) row = std::clamp(row + (n == 0 ? -1 : 1), 0, (int)rows.size() - 1);
        auto& r = rows[row];
        if (n == 2 || n == 3) { if (r.kind != Button) r.change(n == 2 ? -1 : 1); }
        if (n == 5) r.change(1);
        spdlog::info("[SF6LAB] menunav {}: tab {} row {} '{}' = {}", n, TABS[tab], row, r.label, r.value());
    }

    // ---- drawing (ImGui frame) ----
    // Build 13: styled after SF6's own menus (dark navy panels, neon magenta, slanted selection bars, condensed caps).
    // Drawn with ImGui's draw list in the embedded Barlow Semi Condensed (OFL); nothing of the game is copied.
    static ImU32 col(int r, int g, int b, int a = 255) { return IM_COL32(r, g, b, a); }

    // parallelogram: x0..x1 at the bottom edge, slanted right by `slant` at the top
    static void slanted(ImDrawList* dl, float x0, float y0, float x1, float y1, float slant, ImU32 fill_l, ImU32 fill_r) {
        const ImVec2 p0{x0 + slant, y0}, p1{x1 + slant, y0}, p2{x1, y1}, p3{x0, y1};
        dl->PrimReserve(6, 4);
        const ImVec2 uv = ImGui::GetFontTexUvWhitePixel();
        const auto idx = (ImDrawIdx)dl->_VtxCurrentIdx;
        dl->PrimWriteVtx(p0, uv, fill_l); dl->PrimWriteVtx(p1, uv, fill_r); dl->PrimWriteVtx(p2, uv, fill_r); dl->PrimWriteVtx(p3, uv, fill_l);
        dl->PrimWriteIdx(idx); dl->PrimWriteIdx((ImDrawIdx)(idx + 1)); dl->PrimWriteIdx((ImDrawIdx)(idx + 2));
        dl->PrimWriteIdx(idx); dl->PrimWriteIdx((ImDrawIdx)(idx + 2)); dl->PrimWriteIdx((ImDrawIdx)(idx + 3));
    }
    static void slanted_outline(ImDrawList* dl, float x0, float y0, float x1, float y1, float slant, ImU32 c, float th) {
        const ImVec2 pts[4]{{x0 + slant, y0}, {x1 + slant, y0}, {x1, y1}, {x0, y1}};
        dl->AddPolyline(pts, 4, c, ImDrawFlags_Closed, th);
    }

    void draw() {
        if (!open.load()) {
            rect_w = 0;
            return;
        }
        std::scoped_lock _{mtx};
        const float W = 760.0f, H = 560.0f;
        ImFont* font = sf6vr_font::g_menu_font;
        ImFont* bold = sf6vr_font::g_menu_font_bold != nullptr ? sf6vr_font::g_menu_font_bold : font;
        ImGui::SetNextWindowPos(ImVec2{20.0f, 20.0f}, ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2{W, H}, ImGuiCond_Always);
        ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4{0, 0, 0, 0});
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2{0, 0});
        ImGui::Begin("##sf6vr_menu", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
            ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav);
        if (font != nullptr) ImGui::PushFont(font);
        auto* dl = ImGui::GetWindowDrawList();
        const ImVec2 o = ImGui::GetWindowPos();
        const float fs = 30.0f; // the embedded font is loaded at 30 px

        // colours (SF6 menu palette)
        const ImU32 PINK = col(255, 46, 154), PINK_DIM = col(255, 46, 154, 90), PURPLE = col(123, 44, 191), WHITE = col(255, 255, 255);
        const ImU32 TEXT = col(232, 228, 245), MUTED = col(150, 140, 185), PANEL_T = col(16, 12, 38, 245), PANEL_B = col(6, 5, 18, 245);

        auto text = [&](ImFont* f, float size, float x, float y, ImU32 c, const char* t, float wrap = 0.0f) {
            dl->AddText(f != nullptr ? f : ImGui::GetFont(), size, ImVec2{o.x + x, o.y + y}, c, t, nullptr, wrap);
        };
        auto width = [&](ImFont* f, float size, const char* t) {
            return (f != nullptr ? f : ImGui::GetFont())->CalcTextSizeA(size, FLT_MAX, 0.0f, t).x;
        };

        // panel: navy gradient, neon edge, a pink strip along the left
        dl->AddRectFilledMultiColor(o, ImVec2{o.x + W, o.y + H}, PANEL_T, PANEL_T, PANEL_B, PANEL_B);
        dl->AddRect(o, ImVec2{o.x + W, o.y + H}, PINK, 0.0f, 0, 2.0f);
        dl->AddRectFilled(ImVec2{o.x, o.y}, ImVec2{o.x + 6.0f, o.y + H}, PINK);

        // title (neon: soft copies behind, then the text)
        const char* title = "STREET FIGHTER 6 VR";
        const float ts = fs * 1.25f;
        for (int k = 1; k <= 2; ++k) {
            text(bold, ts, 28.0f - k, 16.0f, col(255, 46, 154, 70), title);
            text(bold, ts, 28.0f + k, 16.0f, col(255, 46, 154, 70), title);
        }
        text(bold, ts, 28.0f, 16.0f, col(255, 170, 215), title);
        const std::string ver = VERSION;
        text(font, fs * 0.7f, W - 24.0f - width(font, fs * 0.7f, ver.c_str()), 26.0f, MUTED, ver.c_str());
        dl->AddLine(ImVec2{o.x + 20.0f, o.y + 60.0f}, ImVec2{o.x + W - 20.0f, o.y + 60.0f}, PINK_DIM, 1.5f);

        float y = 68.0f;
        if (!notice.empty()) {
            text(font, fs * 0.75f, 28.0f, y, col(255, 110, 90), notice.c_str(), W - 56.0f);
            y += fs * 0.75f * 2.2f;
        }

        // tabs: slanted plates, the current one filled pink to purple
        {
            const float tsz = fs * 0.72f, gap = 8.0f, h = 30.0f, slant = 8.0f;
            float x = 24.0f;
            for (int i = 0; i < (int)TABS.size(); ++i) {
                const float tw = width(bold, tsz, TABS[i]) + 26.0f;
                if (i == tab) {
                    slanted(dl, o.x + x, o.y + y, o.x + x + tw, o.y + y + h, slant, PINK, PURPLE);
                    text(bold, tsz, x + 13.0f + slant * 0.5f, y + (h - tsz) * 0.5f, WHITE, TABS[i]);
                } else {
                    slanted_outline(dl, o.x + x, o.y + y, o.x + x + tw, o.y + y + h, slant, col(120, 100, 170, 160), 1.0f);
                    text(bold, tsz, x + 13.0f + slant * 0.5f, y + (h - tsz) * 0.5f, MUTED, TABS[i]);
                }
                x += tw + gap;
            }
            y += h + 18.0f;
        }

        // rows: the selected one on a slanted bar with < value >
        auto rows = rows_for(tab);
        const float rh = 42.0f, rx0 = 24.0f, rx1 = W - 34.0f;
        for (int i = 0; i < (int)rows.size(); ++i) {
            const bool sel = i == row;
            const auto v = rows[i].value();
            const float ry = y + i * rh;
            if (sel) {
                slanted(dl, o.x + rx0, o.y + ry, o.x + rx1, o.y + ry + rh - 6.0f, 10.0f, col(255, 46, 154, 235), col(123, 44, 191, 235));
                slanted_outline(dl, o.x + rx0, o.y + ry, o.x + rx1, o.y + ry + rh - 6.0f, 10.0f, col(255, 170, 215), 1.5f);
            } else {
                dl->AddLine(ImVec2{o.x + rx0 + 8.0f, o.y + ry + rh - 4.0f}, ImVec2{o.x + rx1, o.y + ry + rh - 4.0f}, col(90, 70, 140, 90), 1.0f);
            }
            const float ty = ry + (rh - 6.0f - fs) * 0.5f;
            text(sel ? bold : font, fs, rx0 + 22.0f, ty, sel ? WHITE : TEXT, rows[i].label);
            const std::string vs = (sel && rows[i].kind != Button) ? ("<   " + v + "   >") : v;
            text(sel ? bold : font, fs, rx1 - 18.0f - width(sel ? bold : font, fs, vs.c_str()), ty, sel ? WHITE : MUTED, vs.c_str());
        }

        // explanation area: its own darker plate above the footer
        const float ey = H - 150.0f;
        dl->AddRectFilled(ImVec2{o.x + 20.0f, o.y + ey}, ImVec2{o.x + W - 20.0f, o.y + H - 46.0f}, col(0, 0, 0, 120));
        dl->AddLine(ImVec2{o.x + 20.0f, o.y + ey}, ImVec2{o.x + W - 20.0f, o.y + ey}, PINK_DIM, 1.5f);
        if (!rows.empty()) {
            text(font, fs * 0.72f, 32.0f, ey + 10.0f, TEXT, rows[row].help().c_str(), W - 64.0f);
        }

        // footer: buttons as SF6 shows them (letter in a coloured dot, then the action)
        {
            float fx = 28.0f;
            const float fy = H - 36.0f, fz = fs * 0.68f;
            auto hint = [&](const char* btn, ImU32 bc, const char* what) {
                const float r = fz * 0.55f;
                dl->AddCircleFilled(ImVec2{o.x + fx + r, o.y + fy + fz * 0.5f}, r, bc);
                const float bw = width(bold, fz * 0.8f, btn);
                text(bold, fz * 0.8f, fx + r - bw * 0.5f, fy + fz * 0.1f, col(20, 15, 35), btn);
                fx += r * 2.0f + 8.0f;
                text(font, fz, fx, fy, MUTED, what);
                fx += width(font, fz, what) + 22.0f;
            };
            hint("A", col(110, 200, 90), "Select");
            hint("B", col(230, 70, 70), "Close");
            text(font, fz, fx, fy, MUTED, "D-pad  Move / change      LB RB  Tabs");
        }

        rect_x = o.x; rect_y = o.y; rect_w = W; rect_h = H;
        if (font != nullptr) ImGui::PopFont();
        ImGui::End();
        ImGui::PopStyleVar(3);
        ImGui::PopStyleColor(1);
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
