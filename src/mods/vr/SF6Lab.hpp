#pragma once

// SF6VR feasibility lab code (2026-11-25). Lab switches only, read from <game>\reframework\data\sf6vr_cmd.txt:
//   pace <hz>     tick pacing: game ticks stay at 60 a second, extra stereo pairs (no game tick) fill the headset rate.
//                 pace 0 turns it off.
//   maxfps <f>    force via.Application MaxFps every tick (0 = leave the game's own value).
//   snap          save both eyes of the next stereo pair as PNG in reframework\data\snapshots, with the game tick of each.
// Every 5 s one SF6LAB line: game ticks, stereo pairs (left eye copies), extra pairs, pairs whose two eyes came from
// different game ticks, renders, MaxFps.

#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <set>
#include <cmath>
#include <array>
#include <vector>
#include <Windows.h>
#include <timeapi.h>
#pragma comment(lib, "winmm.lib")

#include <spdlog/spdlog.h>
#include <utility/Module.hpp>

#include "SF6GpuTime.hpp"
#include "SF6Keys.hpp"

namespace sf6lab {
struct Lab {
    static Lab& get() {
        static Lab lab{};
        return lab;
    }

    std::atomic<uint64_t> ticks{0};
    std::atomic<uint64_t> pairs{0};
    std::atomic<uint64_t> extra_pairs{0};
    std::atomic<uint64_t> eye_mismatch{0};
    std::atomic<uint64_t> renders{0};

    std::atomic<float> pace_hz{0.0f};
    // wait for the render thread after each right eye, so the next game tick never runs while an eye of this tick is
    // still being drawn (SF6 renders on its own thread, one frame behind; RE_NOTES 2026-11-26). Lab: "syncrender 0/1"
    std::atomic<bool> sync_render{true};
    std::atomic<uint64_t> presents{0};
    uint64_t present_offset{0};          // eye images presented (render thread)
    std::atomic<uint64_t> sync_waits{0}, sync_timeouts{0}, sync_wait_us{0};
    // Main thread, before a game tick: wait until every eye started so far has been presented (50 ms at most)
    void wait_presents_before_tick() {
        if (!sync_render.load() || pace_hz.load() <= 0.0f) {
            return;
        }
        // renders that never present (before VR was ready) are carried as an offset after a timeout
        const auto target = renders.load() - present_offset;
        if (presents.load() >= target) {
            return;
        }
        ++sync_waits;
        const auto t0 = std::chrono::steady_clock::now();
        while (presents.load() < target) {
            if (std::chrono::steady_clock::now() - t0 > std::chrono::milliseconds(50)) {
                ++sync_timeouts;
                present_offset += target - presents.load();
                spdlog::info("[SF6LAB] render sync timeout: {} renders not presented after 50 ms, carried as offset {}", target - presents.load(), present_offset);
                break;
            }
            YieldProcessor();
            SwitchToThread();
        }
        sync_wait_us += (uint64_t)std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - t0).count();
    }
    std::atomic<float> force_max_fps{0.0f};
    // build 1: pacing follows the headset by default; a lab "pace"/"maxfps" command overrides it
    std::atomic<bool> lab_override{false};
    std::atomic<bool> smooth_mode{false}; // set each tick from SF6Smooth
    // v1.0.2 (World Tour): outside fights the game ticks at the headset rate with no repeated pairs and no render sync
    // (RE_NOTES 2026-12-01). in_fight is set each tick from SF6Smooth::fight_running (app.BattleFlow.Update seen in 300 ms).
    // world_pace: menu "Outside fights" (sf6vr.ini world_pacing), lab "worldpace 0|1".
    std::atomic<bool> in_fight{false};
    std::atomic<bool> world_pace{true};
    std::atomic<int> cmd_worldpace{-1}, cmd_wt30{-1}, cmd_catchup{-1}, cmd_lightshaft{-1};
    std::atomic<float> fake_hz{0.0f};
    std::mutex skip_mtx{};
    std::vector<std::string> chain_skip{};
    std::vector<std::string> chain_pre{};
    std::atomic<bool> chain_pre_after_begin{false};
    std::atomic<bool> rf_dec{false};
    std::atomic<int> rf_mode{1};
    std::atomic<float> smooth_max_hz{120.0f};
    std::atomic<bool> delay_render{true};
    std::atomic<int> layer_upd{0};
    std::atomic<bool> job_dump{false};
    std::atomic<bool> cam_info{false};
    std::atomic<float> hud_dx{0.0f}, hud_dy{0.0f}; // lab "hudoff <x> <y>": extra HUD/menu plane offset in m (view the plane off-axis on RigB)
    std::atomic<float> head_yaw{0.0f}, head_pitch{0.0f}; // lab "headyaw <deg> [pitch]": fake head turn on RigB (null driver headset does not move)
    std::atomic<int> gui_mat_log{0}; // lab "guimat <n>": log the next n world GUI plane placements
    std::atomic<bool> taa_on{true}; // lab "taa 0|1": SF6 forces TAA on (build 10); 0 forces it off for A/B tests
    std::atomic<int> scene_diff{0}; // lab "scenediff N" (read only, leaf flicker)
    std::atomic<float> gui_zscale{0.001f}; // lab "hudz <f>": depth scale of world GUI planes; build 10 default 0.001 (Steve's issue 2: SF6 HUD parts are tilted 50/37 degrees in 3D for the flat GUI's own perspective; flattened they draw level as on the monitor). "hudz 1" = build 9
    std::atomic<bool> proj_primary_only{true}; // lab "projall 1" = praydog's original (every camera gets the headset projection) // lab "caminfo" // lab "jobdump": log the EntityRenderer job structs (read only)
    std::atomic<bool> layer_all{false};
    std::atomic<int> bisect{0}, bisect_mask{0x1ff}; // lab "bisect <n> [mask]"
    std::atomic<int> g2_log{0};
    std::atomic<bool> g2_flip{false}; // lab "layerupd 0|1|2" // lab "delayrender 0/1" // lab "smoothmax <hz>" // rfdec 1 = step back, rfdec 2 = step forward
    std::vector<std::string> chain_pre_list() {
        std::scoped_lock _{skip_mtx};
        return chain_pre;
    }
    bool chain_skipped(std::string_view n) {
        std::scoped_lock _{skip_mtx};
        for (auto& x : chain_skip) { if (x == n) return true; }
        return false;
    }
    std::atomic<int> cmd_smooth{-1}, cmd_fill{-1}, cmd_smode{-1}, cmd_altlift{-1}, cmd_redirty{-1}, cmd_eyefix{-1}, cmd_eyelog{-1}, cmd_meshdiff{-1}, cmd_syncx{-1}, cmd_menu{-1}, cmd_menunav{-1}, cmd_alphatest{-99}; // lab "menu 0|1", "menunav 0..5" (up down left right tab A): drive the mod menu without keys // lab "smooth 0/1", "smoothfill 0/1", applied in VR.cpp
    float headset_hz{0.0f};      // highest steady rate seen (a lower report is usually smoothing)

    // Called each tick with the runtime's display period in ns (0 = VR not running).
    void follow_headset(int64_t period_ns) {
        if (lab_override.load()) {
            return;
        }
        if (period_ns <= 0) {
            if (pace_hz.load() != 0.0f) {
                spdlog::info("[SF6VR] PACING off: VR not running");
            }
            pace_hz = 0.0f;
            force_max_fps = 0.0f;
            return;
        }
        // lab "fakehz <n>": act as if the headset ran at n Hz (RigB's fake headset runs 144; its virtual display has no 72)
        const float hz = fake_hz.load() > 0.0f ? fake_hz.load() : std::round(1.0e9f / (float)period_ns);
        if (fake_hz.load() > 0.0f) {
            headset_hz = hz;
        }
        if (hz < 30.0f || hz > 250.0f) {
            return;
        }
        // standards TECHNIQUES.md "Never cap below the full rate": keep the highest rate; follow a lower one only when
        // it is not 1/2, 2/3 or 1/3 of it (smoothing) and has held for about 20 s
        static float s_lower{0.0f};
        static std::chrono::steady_clock::time_point s_lower_since{};
        const auto now = std::chrono::steady_clock::now();
        if (hz > headset_hz) {
            headset_hz = hz;
            s_lower = 0.0f;
        } else if (hz < headset_hz - 0.5f) {
            const float r = hz / headset_hz;
            const bool smoothing = std::abs(r - 0.5f) < 0.02f || std::abs(r - 2.0f / 3.0f) < 0.02f || std::abs(r - 1.0f / 3.0f) < 0.02f;
            if (!smoothing) {
                if (s_lower != hz) {
                    s_lower = hz;
                    s_lower_since = now;
                } else if (now - s_lower_since > std::chrono::seconds(20)) {
                    spdlog::info("[SF6VR] PACING the headset now runs at {:.0f} Hz (was {:.0f}), following it", hz, headset_hz);
                    headset_hz = hz;
                }
            }
        } else {
            s_lower = 0.0f;
        }
        // Smooth motion (SF6Smooth.hpp): the game ticks at the headset rate, no extra pairs. Otherwise 60 ticks plus extra pairs.
        // MaxFps above about 120 froze the fight clock (RigB 144 Hz, RE_NOTES 2026-11-28): with extra pairs the game loop runs 60
        // times a second anyway, so above 120 Hz the game's cap is 90.
        // v1.0.2: outside fights (World Tour streets, menus) the game is not tick locked (game time is real time), so it simply
        // ticks at the headset rate: no repeated pairs, no render sync. Fights keep their pacing (smooth motion or build 1).
        const bool world = !smooth_mode.load() && world_pace.load() && !in_fight.load();
        const float want_pace = (smooth_mode.load() || world) ? 0.0f : headset_hz;
        const float want_max = smooth_mode.load() ? headset_hz : world ? (std::min)(headset_hz, 120.0f) : (headset_hz > 120.5f ? 90.0f : headset_hz);
        if (pace_hz.load() != want_pace || force_max_fps.load() != want_max) {
            if (world) {
                spdlog::info("[SF6VR] PACING outside fights: game ticks at the headset rate ({:.0f} a second), no repeated pairs, no render sync", want_max);
            } else if (want_pace > 0.0f) {
                spdlog::info("[SF6VR] PACING game logic 60 ticks a second, headset {:.0f} Hz: {:.2f} stereo pairs per tick, game MaxFps {:.0f}",
                    headset_hz, headset_hz / 60.0f, want_max);
            } else {
                spdlog::info("[SF6VR] PACING smooth motion: game ticks at {:.0f} a second (headset rate), no extra pairs, fight held to 60", want_max);
            }
            pace_hz = want_pace;
            force_max_fps = want_max;
        }
    }
    double pace_credit{0.0};

    // tick of the last left eye copied, for the per-pair check
    uint64_t left_eye_tick{0};
    // game tick of the scene each render started from (BeginRendering on the main thread), by frame count; the copy
    // happens at present, later, on the render thread, when the game thread may have moved on (async rendering)
    std::array<std::atomic<uint64_t>, 16> render_tick{};

    // the mod's own cap: stereo pairs at pace_hz, deadline based (standards TECHNIQUES.md "The mod's frame cap")
    LARGE_INTEGER qpf{}, deadline{};
    std::atomic<uint64_t> cap_wait_us{0};
    // pair-to-pair interval (left eye starts), average and maximum per 5 s window
    LARGE_INTEGER last_pair{};
    double int_sum_ms{0.0}, int_max_ms{0.0};
    uint64_t int_n{0}, late_pairs{0};
    void note_pair_start() {
        LARGE_INTEGER now{};
        QueryPerformanceCounter(&now);
        if (qpf.QuadPart == 0) {
            QueryPerformanceFrequency(&qpf);
        }
        if (last_pair.QuadPart != 0) {
            const double ms = (double)(now.QuadPart - last_pair.QuadPart) * 1000.0 / (double)qpf.QuadPart;
            int_sum_ms += ms;
            int_max_ms = (std::max)(int_max_ms, ms);
            ++int_n;
            const float ref_hz = pace_hz.load() > 0.0f ? pace_hz.load() : force_max_fps.load(); // world pacing: the headset rate
            if (ref_hz > 0.0f && ms > 1500.0 / ref_hz) {
                ++late_pairs; // more than 1.5 headset periods
            }
        }
        last_pair = now;
    }

    void cap_wait() {
        note_pair_start();
        const auto hz = pace_hz.load();
        if (hz <= 0.0f) {
            deadline.QuadPart = 0;
            return;
        }
        if (qpf.QuadPart == 0) {
            QueryPerformanceFrequency(&qpf);
            timeBeginPeriod(1);
        }
        const auto period = (LONGLONG)((double)qpf.QuadPart / hz);
        LARGE_INTEGER now{};
        QueryPerformanceCounter(&now);
        if (deadline.QuadPart == 0 || now.QuadPart - deadline.QuadPart > period) {
            deadline.QuadPart = now.QuadPart; // re-anchor when more than one period late
        }
        const auto start = now.QuadPart;
        while (now.QuadPart < deadline.QuadPart) {
            const auto left_ms = (double)(deadline.QuadPart - now.QuadPart) * 1000.0 / qpf.QuadPart;
            if (left_ms > 2.0) {
                Sleep(1);
            } else {
                YieldProcessor();
            }
            QueryPerformanceCounter(&now);
        }
        cap_wait_us += (uint64_t)((now.QuadPart - start) * 1000000 / qpf.QuadPart);
        deadline.QuadPart += period;
    }

    // lab trace: 'trace' command records the next 600 events (B = BeginRendering on the main thread with frame count and
    // tick, U = UpdateBehavior tick, P = present with the frame count it uses and the tick it assigns) and logs them
    struct TraceEv { char k; uint32_t thread; uint64_t fc; uint64_t tick; int64_t t_us; };
    std::array<TraceEv, 600> trace{};
    std::atomic<int> trace_n{-1};
    std::mutex trace_mtx{};
    void tr(char k, uint64_t fc, uint64_t tick) {
        if (trace_n.load() < 0) return;
        std::scoped_lock _{trace_mtx};
        const int n = trace_n.load();
        if (n < 0 || n >= (int)trace.size()) return;
        LARGE_INTEGER now{}, f{}; QueryPerformanceCounter(&now); QueryPerformanceFrequency(&f);
        trace[n] = TraceEv{k, GetCurrentThreadId(), fc, tick, now.QuadPart * 1000000 / f.QuadPart};
        trace_n = n + 1;
        if (n + 1 == (int)trace.size()) {
            std::string out{};
            for (auto& e : trace) out += fmt::format("{}{}:{}:{}@{} ", e.k, e.thread % 1000, e.fc, e.tick, e.t_us % 100000000);
            spdlog::info("[SF6LAB] TRACE {}", out);
            trace_n = -1;
        }
    }

    // lab: which GUI objects are drawn ("guinames" logs each new name for 10 s) and which to skip ("hidegui <name>", "hidegui -" clears)
    std::mutex gui_mtx{};
    std::set<std::string> gui_seen{};
    std::set<std::string> gui_hidden{};
    std::set<std::string> gui_keep{}; // lab "keepgui <name>": leave that GUI on the screen (praydog's overlay path), "keepgui -" clears
    bool gui_keep_screen(const std::string& name) {
        std::scoped_lock _{gui_mtx};
        return gui_keep.count(name) != 0 || gui_keep.count("*") != 0;
    }
    std::chrono::steady_clock::time_point gui_log_until{};
    bool gui_should_draw(const std::string& name) {
        std::scoped_lock _{gui_mtx};
        if (std::chrono::steady_clock::now() < gui_log_until && gui_seen.insert(name).second) {
            spdlog::info("[SF6LAB] GUI drawn: {}", name);
        }
        return gui_hidden.empty() || gui_hidden.count(name) == 0;
    }

    std::atomic<int> snap_state{0}; // 0 idle, 1 wanted (waiting for a left eye), 2 left copied, 3 both copied
    uint64_t snap_tick[2]{};
    std::string snap_stem{};

    std::chrono::steady_clock::time_point last_stats{std::chrono::steady_clock::now()};
    std::chrono::steady_clock::time_point last_cmd{std::chrono::steady_clock::now()};
    uint64_t s_ticks{0}, s_pairs{0}, s_extra{0}, s_mismatch{0}, s_renders{0}, s_wait{0};

    static std::filesystem::path data_dir() {
        const auto exe = utility::get_module_path(utility::get_executable());
        return std::filesystem::path{exe.value_or("")}.parent_path() / "reframework" / "data";
    }

    // Called once per game tick (UpdateBehavior).
    void on_tick(float current_max_fps) {
        ++ticks;

        const auto now = std::chrono::steady_clock::now();

        if (now - last_cmd >= std::chrono::seconds(1)) {
            last_cmd = now;
            poll_commands();
        }

        if (now - last_stats >= std::chrono::seconds(5)) {
            const auto span = std::chrono::duration<double>(now - last_stats).count();
            last_stats = now;
            const auto t = ticks.load(), p = pairs.load(), e = extra_pairs.load(), m = eye_mismatch.load(), r = renders.load(), w = cap_wait_us.load();
            spdlog::info("[SF6LAB] {:.2f} s: game ticks {:.1f}/s, stereo pairs {:.1f}/s (extra {:.1f}/s), pairs with eyes from different ticks {}, renders {:.1f}/s, cap wait {:.2f} ms per pair, MaxFps {:.0f}, pace {:.0f} Hz",
                span, (t - s_ticks) / span, (p - s_pairs) / span, (e - s_extra) / span, m - s_mismatch, (r - s_renders) / span,
                (p - s_pairs) > 0 ? (double)(w - s_wait) / 1000.0 / (double)(p - s_pairs) : 0.0, current_max_fps, pace_hz.load());
            spdlog::info("[SF6LAB] render sync {}: waits {}, timeouts {}, {:.2f} ms waited per second, presents {} renders {}",
                sync_render.load() ? "on" : "off", sync_waits.load(), sync_timeouts.load(), sync_wait_us.load() / 1000.0 / span, presents.load(), renders.load());
            // SF6's fights move one fight frame per game tick, so game speed = ticks per second / 60
            const double speed = (t - s_ticks) / span / 60.0;
            if (pace_hz.load() > 0.0f) {
                spdlog::info("[SF6VR] SPEED game speed {:.3f} ({:.1f} ticks a second for 60), headset {:.0f} Hz{}", speed, (t - s_ticks) / span,
                    pace_hz.load(), (speed < 0.98 || speed > 1.02) ? " -- OFF by more than 2 percent (a load or hitch in this window?)" : "");
            }
            double gpu_avg = 0.0, gpu_max = 0.0;
            sf6vr::GpuTime::get().take(gpu_avg, gpu_max);
            const float per_hz = pace_hz.load() > 0.0f ? pace_hz.load() : force_max_fps.load();
            spdlog::info("[SF6VR] PERF {:.1f} pairs/s, GPU interval per pair avg {:.2f} ms max {:.2f} ms, pair interval avg {:.2f} ms max {:.2f} ms, late pairs {}, mod cap wait {:.2f} ms per pair, render sync wait {:.2f} ms/s, period {:.2f} ms, repeated pairs {:.1f}/s, pacing {}",
                (p - s_pairs) / span, gpu_avg, gpu_max, int_n ? int_sum_ms / int_n : 0.0, int_max_ms, late_pairs, (p - s_pairs) > 0 ? (double)(w - s_wait) / 1000.0 / (double)(p - s_pairs) : 0.0,
                sync_wait_us.load() / 1000.0 / span, per_hz > 0.0f ? 1000.0 / per_hz : 0.0, (e - s_extra) / span,
                smooth_mode.load() ? "fight (smooth)" : pace_hz.load() > 0.0f ? (in_fight.load() ? "fight (60 + repeats)" : "60 + repeats") : "headset rate");
            int_sum_ms = 0.0; int_max_ms = 0.0; int_n = 0; late_pairs = 0; sync_wait_us = 0;
            s_ticks = t; s_pairs = p; s_extra = e; s_mismatch = m; s_renders = r; s_wait = w;
        }

        if (pace_hz.load() > 0.0f) {
            pace_credit += pace_hz.load() / 60.0;
            if (pace_credit > 4.0) {
                pace_credit = 4.0;
            }
        }
    }

    // Called after the tick's normal stereo pair; true when one more pair (no game tick) is due.
    bool want_extra_pair() {
        if (pace_hz.load() <= 0.0f) {
            pace_credit = 0.0;
            return false;
        }
        // after_normal_pair() already took this tick's normal pair off the credit
        if (pace_credit >= 1.0) {
            pace_credit -= 1.0;
            return true;
        }
        return false;
    }

    void after_normal_pair() {
        if (pace_hz.load() > 0.0f) {
            pace_credit -= 1.0;
            if (pace_credit < 0.0) {
                pace_credit = 0.0;
            }
        }
    }

    void request_snapshot(const char* why) {
        snap_stem = fmt::format("snap_{}", std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count());
        snap_state = 1;
        spdlog::info("[SF6VR] SNAPSHOT requested ({}): {}", why, snap_stem);
    }

    void poll_commands() {
        // Release 1.0: lab commands are off unless reframework\data\sf6vr_lab_enable.txt exists (RigB only; players never have it).
        static const bool s_lab_enabled = [] {
            std::error_code e{};
            const bool on = std::filesystem::exists(data_dir() / "sf6vr_lab_enable.txt", e);
            spdlog::info("[SF6VR] LAB commands {}", on ? "ENABLED (sf6vr_lab_enable.txt present)" : "off (release default)");
            sf6vr::keys::lab = on;
            return on;
        }();
        if (!s_lab_enabled) {
            return;
        }
        const auto path = data_dir() / "sf6vr_cmd.txt";
        std::error_code ec{};
        if (!std::filesystem::exists(path, ec) || std::filesystem::file_size(path, ec) == 0) {
            return;
        }
        std::ifstream in{path};
        std::string line{};
        std::vector<std::string> lines{};
        while (std::getline(in, line)) {
            lines.push_back(line);
        }
        in.close();
        std::ofstream{path, std::ios::trunc};

        for (auto& l : lines) {
            if (l.rfind("auto", 0) == 0) {
                lab_override = false;
                headset_hz = 0.0f;
                spdlog::info("[SF6LAB] cmd auto: pacing follows the headset");
            } else if (l.rfind("g2log ", 0) == 0) {
                g2_log = std::stoi(l.substr(6));
            } else if (l.rfind("g2flip ", 0) == 0) {
                g2_flip = (l.substr(7) == "1");
                spdlog::info("[SF6LAB] cmd g2flip {}", g2_flip.load());
            } else if (l.rfind("bisect ", 0) == 0) {
                int n = 0, m = 0x1ff;
                sscanf(l.c_str() + 7, "%d %x", &n, &m);
                bisect = n; bisect_mask = m;
                spdlog::info("[SF6LAB] cmd bisect {} mask {:x}", n, m);
            } else if (l.rfind("hudoff ", 0) == 0) {
                float x = 0, y = 0;
                sscanf(l.c_str() + 7, "%f %f", &x, &y);
                hud_dx = x; hud_dy = y;
                spdlog::info("[SF6LAB] cmd hudoff {:.2f} {:.2f}", x, y);
            } else if (l.rfind("headyaw ", 0) == 0) {
                float y = 0, pch = 0;
                sscanf(l.c_str() + 8, "%f %f", &y, &pch);
                head_yaw = y; head_pitch = pch;
                spdlog::info("[SF6LAB] cmd headyaw {:.1f} pitch {:.1f}", y, pch);
            } else if (l.rfind("guimat ", 0) == 0) {
                gui_mat_log = atoi(l.c_str() + 7);
                spdlog::info("[SF6LAB] cmd guimat {}", gui_mat_log.load());
            } else if (l.rfind("taa ", 0) == 0) {
                taa_on = (l.substr(4) != "0");
                spdlog::info("[SF6LAB] cmd taa {}", taa_on.load() ? "on" : "off");
            } else if (l.rfind("hudz ", 0) == 0) {
                gui_zscale = (float)atof(l.c_str() + 5);
                spdlog::info("[SF6LAB] cmd hudz {:.3f}", gui_zscale.load());
            } else if (l.rfind("projall ", 0) == 0) {
                proj_primary_only = (l.substr(8) != "1");
                spdlog::info("[SF6LAB] cmd projall: headset projection on {}", proj_primary_only.load() ? "the main camera only" : "every camera");
            } else if (l == "caminfo") {
                cam_info = true;
            } else if (l == "jobdump") {
                job_dump = true;
            } else if (l.rfind("layerupd ", 0) == 0) {
                layer_upd = std::stoi(l.substr(9)) % 10;
                layer_all = std::stoi(l.substr(9)) >= 10; // 11/12 = every layer
                spdlog::info("[SF6LAB] cmd layerupd {}", layer_upd.load());
            } else if (l.rfind("delayrender ", 0) == 0) {
                delay_render = (l.substr(12) == "1");
                spdlog::info("[SF6LAB] cmd delayrender {}", delay_render.load());
            } else if (l.rfind("smoothmax ", 0) == 0) {
                smooth_max_hz = std::stof(l.substr(10));
                spdlog::info("[SF6LAB] cmd smoothmax {}", smooth_max_hz.load());
            } else if (l.rfind("rfdec ", 0) == 0) {
                rf_mode = std::stoi(l.substr(6));
                rf_dec = rf_mode.load() != 0;
                spdlog::info("[SF6LAB] cmd rfdec {}", rf_dec.load());
            } else if (l.rfind("eyefix ", 0) == 0) {
                cmd_eyefix = std::stoi(l.substr(7));
            } else if (l.rfind("scenediff ", 0) == 0) {
                scene_diff = std::stoi(l.substr(10));
                spdlog::info("[SF6LAB] cmd scenediff {}", scene_diff.load());
            } else if (l.rfind("alphatest ", 0) == 0) {
                cmd_alphatest = std::stoi(l.substr(10));
                spdlog::info("[SF6LAB] cmd alphatest {}", cmd_alphatest.load());
            } else if (l.rfind("menunav ", 0) == 0) {
                cmd_menunav = std::stoi(l.substr(8));
            } else if (l.rfind("fwkeys ", 0) == 0) {
                sf6vr::keys::guard = std::stoi(l.substr(7)) != 0;
                spdlog::info("[SF6LAB] cmd fwkeys {}", sf6vr::keys::guard.load() ? 1 : 0);
            } else if (l.rfind("rawkbd ", 0) == 0) {
                sf6vr::keys::cmd_rawkbd = std::stoi(l.substr(7), nullptr, 16);
                spdlog::info("[SF6LAB] cmd rawkbd {:x}", sf6vr::keys::cmd_rawkbd.load());
            } else if (l.rfind("keepactive ", 0) == 0) {
                sf6vr::keys::keep_active = std::stoi(l.substr(11)) != 0;
                spdlog::info("[SF6LAB] cmd keepactive {}", sf6vr::keys::keep_active.load() ? 1 : 0);
            } else if (l.rfind("noinactive ", 0) == 0) {
                sf6vr::keys::noinactive = std::stoi(l.substr(11)) != 0;
                spdlog::info("[SF6LAB] cmd noinactive {}", sf6vr::keys::noinactive.load() ? 1 : 0);
            } else if (l.rfind("rawfix ", 0) == 0) {
                sf6vr::keys::rawfix = std::stoi(l.substr(7)) != 0;
                spdlog::info("[SF6LAB] cmd rawfix {}", sf6vr::keys::rawfix.load() ? 1 : 0);
            } else if (l.rfind("fwmenu ", 0) == 0) {
                sf6vr::keys::cmd_fwmenu = std::stoi(l.substr(7));
                spdlog::info("[SF6LAB] cmd fwmenu {}", sf6vr::keys::cmd_fwmenu.load());
            } else if (l.rfind("menu ", 0) == 0) {
                cmd_menu = std::stoi(l.substr(5));
            } else if (l.rfind("syncx ", 0) == 0) {
                cmd_syncx = std::stoi(l.substr(6));
                spdlog::info("[SF6LAB] cmd syncx {}", cmd_syncx.load());
            } else if (l.rfind("meshdiff ", 0) == 0) {
                cmd_meshdiff = std::stoi(l.substr(9));
                spdlog::info("[SF6LAB] cmd meshdiff {}", cmd_meshdiff.load());
            } else if (l.rfind("eyelog ", 0) == 0) {
                cmd_eyelog = std::stoi(l.substr(7));
            } else if (l.rfind("redirty ", 0) == 0) {
                cmd_redirty = std::stoi(l.substr(8));
                spdlog::info("[SF6LAB] cmd redirty {}", cmd_redirty.load());
            } else if (l.rfind("altlift ", 0) == 0) {
                cmd_altlift = std::stoi(l.substr(8));
                spdlog::info("[SF6LAB] cmd altlift {}", cmd_altlift.load());
            } else if (l.rfind("chainpos ", 0) == 0) {
                chain_pre_after_begin = (l.substr(9) == "1");
                spdlog::info("[SF6LAB] cmd chainpos {}", chain_pre_after_begin.load() ? "after BeginRendering" : "before the pass");
            } else if (l.rfind("chainpre ", 0) == 0) {
                std::scoped_lock _{skip_mtx};
                const auto n = l.substr(9);
                if (n == "none") chain_pre.clear(); else chain_pre.push_back(n);
                spdlog::info("[SF6LAB] cmd chainpre {} ({} added)", n, chain_pre.size());
            } else if (l.rfind("chainskip ", 0) == 0) {
                std::scoped_lock _{skip_mtx};
                const auto n = l.substr(10);
                if (n == "none") chain_skip.clear(); else chain_skip.push_back(n);
                spdlog::info("[SF6LAB] cmd chainskip {} ({} skipped)", n, chain_skip.size());
            } else if (l.rfind("worldpace ", 0) == 0) {
                cmd_worldpace = std::stoi(l.substr(10));
                spdlog::info("[SF6LAB] cmd worldpace {}", cmd_worldpace.load());
            } else if (l.rfind("wt30 ", 0) == 0) {
                cmd_wt30 = std::stoi(l.substr(5));
                spdlog::info("[SF6LAB] cmd wt30 {}", cmd_wt30.load());
            } else if (l.rfind("fakehz ", 0) == 0) {
                fake_hz = std::stof(l.substr(7));
                spdlog::info("[SF6LAB] cmd fakehz {}", fake_hz.load());
            } else if (l.rfind("smoothmode ", 0) == 0) {
                cmd_smode = std::stoi(l.substr(11));
                spdlog::info("[SF6LAB] cmd smoothmode {}", cmd_smode.load());
            } else if (l.rfind("lightshaft ", 0) == 0) {
                cmd_lightshaft = std::stoi(l.substr(11));
                spdlog::info("[SF6LAB] cmd lightshaft {}", cmd_lightshaft.load());
            } else if (l.rfind("catchup ", 0) == 0) {
                cmd_catchup = std::stoi(l.substr(8));
                spdlog::info("[SF6LAB] cmd catchup {}", cmd_catchup.load());
            } else if (l.rfind("smooth ", 0) == 0) {
                cmd_smooth = std::stoi(l.substr(7));
                spdlog::info("[SF6LAB] cmd smooth {}", cmd_smooth.load());
            } else if (l.rfind("smoothfill ", 0) == 0) {
                cmd_fill = std::stoi(l.substr(11));
                spdlog::info("[SF6LAB] cmd smoothfill {}", cmd_fill.load());
            } else if (l.rfind("pace ", 0) == 0) {
                lab_override = true;
                pace_hz = std::stof(l.substr(5));
                pace_credit = 0.0;
                spdlog::info("[SF6LAB] cmd pace {} Hz", pace_hz.load());
            } else if (l.rfind("maxfps ", 0) == 0) {
                lab_override = true;
                force_max_fps = std::stof(l.substr(7));
                spdlog::info("[SF6LAB] cmd maxfps {}", force_max_fps.load());
            } else if (l.rfind("syncrender ", 0) == 0) {
                sync_render = l.substr(11) != "0";
                spdlog::info("[SF6LAB] cmd syncrender {}", sync_render.load());
            } else if (l.rfind("guinames", 0) == 0) {
                std::scoped_lock _{gui_mtx};
                gui_seen.clear();
                gui_log_until = std::chrono::steady_clock::now() + std::chrono::seconds(10);
                spdlog::info("[SF6LAB] cmd guinames: logging GUI objects drawn for 10 s");
            } else if (l.rfind("keepgui ", 0) == 0) {
                std::scoped_lock _{gui_mtx};
                const auto n = l.substr(8);
                if (n == "-") gui_keep.clear(); else gui_keep.insert(n);
                spdlog::info("[SF6LAB] cmd keepgui {}", n);
            } else if (l.rfind("hidegui ", 0) == 0) {
                std::scoped_lock _{gui_mtx};
                const auto n = l.substr(8);
                if (n == "-") gui_hidden.clear(); else gui_hidden.insert(n);
                spdlog::info("[SF6LAB] cmd hidegui {}", n);
            } else if (l.rfind("trace", 0) == 0) {
                trace_n = 0;
                spdlog::info("[SF6LAB] cmd trace");
            } else if (l.rfind("snap", 0) == 0) {
                request_snapshot("lab command");
                spdlog::info("[SF6LAB] cmd snap {}", snap_stem);
            }
        }
    }
};
}
