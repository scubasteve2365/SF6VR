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

void sf6vr_interp_find_request();
void sf6vr_interp_lift(float m);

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
        const float hz = std::round(1.0e9f / (float)period_ns);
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
        if (pace_hz.load() != headset_hz) {
            spdlog::info("[SF6VR] PACING game logic 60 ticks a second, headset {:.0f} Hz: {:.2f} stereo pairs per tick, game MaxFps {:.0f}",
                headset_hz, headset_hz / 60.0f, headset_hz);
            pace_hz = headset_hz;
            force_max_fps = headset_hz;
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
            if (pace_hz.load() > 0.0f && ms > 1500.0 / pace_hz.load()) {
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

    std::atomic<bool> snap_extra_only{false};   // snapshot only an extra pair (lab: snapextra)
    std::atomic<bool> in_extra_pair{false};     // set while the extra pair renders
    std::array<std::atomic<bool>, 16> render_extra{};

    // lab: which GUI objects are drawn ("guinames" logs each new name for 10 s) and which to skip ("hidegui <name>", "hidegui -" clears)
    std::mutex gui_mtx{};
    std::set<std::string> gui_seen{};
    std::set<std::string> gui_hidden{};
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
            spdlog::info("[SF6VR] PERF {:.1f} pairs/s, GPU interval per pair avg {:.2f} ms max {:.2f} ms, pair interval avg {:.2f} ms max {:.2f} ms, late pairs {}, mod cap wait {:.2f} ms per pair, render sync wait {:.2f} ms/s, period {:.2f} ms",
                (p - s_pairs) / span, gpu_avg, gpu_max, int_n ? int_sum_ms / int_n : 0.0, int_max_ms, late_pairs, (p - s_pairs) > 0 ? (double)(w - s_wait) / 1000.0 / (double)(p - s_pairs) : 0.0,
                sync_wait_us.load() / 1000.0 / span, pace_hz.load() > 0.0f ? 1000.0 / pace_hz.load() : 0.0);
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
            } else if (l.rfind("hidegui ", 0) == 0) {
                std::scoped_lock _{gui_mtx};
                const auto n = l.substr(8);
                if (n == "-") gui_hidden.clear(); else gui_hidden.insert(n);
                spdlog::info("[SF6LAB] cmd hidegui {}", n);
            } else if (l.rfind("fighters", 0) == 0) {
                sf6vr_interp_find_request();
            } else if (l.rfind("lift ", 0) == 0) {
                sf6vr_interp_lift(std::stof(l.substr(5)));
                spdlog::info("[SF6LAB] cmd lift {} m on extra pairs", l.substr(5));
            } else if (l.rfind("snapextra", 0) == 0) {
                snap_extra_only = true;
                request_snapshot("lab, extra pair only");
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
