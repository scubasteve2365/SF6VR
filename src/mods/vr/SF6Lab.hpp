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
#include <array>
#include <vector>
#include <Windows.h>
#include <timeapi.h>
#pragma comment(lib, "winmm.lib")

#include <spdlog/spdlog.h>
#include <utility/Module.hpp>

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
    std::atomic<float> force_max_fps{0.0f};
    double pace_credit{0.0};

    // tick of the last left eye copied, for the per-pair check
    uint64_t left_eye_tick{0};
    // game tick of the scene each render started from (BeginRendering on the main thread), by frame count; the copy
    // happens at present, later, on the render thread, when the game thread may have moved on (async rendering)
    std::array<std::atomic<uint64_t>, 16> render_tick{};

    // the mod's own cap: stereo pairs at pace_hz, deadline based (standards TECHNIQUES.md "The mod's frame cap")
    LARGE_INTEGER qpf{}, deadline{};
    std::atomic<uint64_t> cap_wait_us{0};
    void cap_wait() {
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
            if (l.rfind("pace ", 0) == 0) {
                pace_hz = std::stof(l.substr(5));
                pace_credit = 0.0;
                spdlog::info("[SF6LAB] cmd pace {} Hz", pace_hz.load());
            } else if (l.rfind("maxfps ", 0) == 0) {
                force_max_fps = std::stof(l.substr(7));
                spdlog::info("[SF6LAB] cmd maxfps {}", force_max_fps.load());
            } else if (l.rfind("snap", 0) == 0) {
                snap_stem = fmt::format("snap_{}", std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count());
                snap_state = 1;
                spdlog::info("[SF6LAB] cmd snap {}", snap_stem);
            }
        }
    }
};
}
