#pragma once

// SF6VR smooth motion (Steve chose "option 2", 2026-11-28).
// SF6's fight runs one fight frame per game tick. To show fights at the headset rate (72 or 90 Hz) without speeding them up:
// - during a fight the game ticks at the headset rate (no extra stereo pairs; MaxFps = headset rate),
// - the fight update (app.BattleFlow.Update) is skipped on the ticks that would make the fight faster than 60 frames a second
//   (1 tick in 6 at 72 Hz, 1 in 3 at 90 Hz), timed by the real clock so the fight stays at exactly 60 frames a second,
// - on a skipped ("held") tick the fighters would repeat the last pose, so the mod poses them half a frame further on
//   (each joint and the fighter's root: last pose + half of the last frame's motion), written right after the game's
//   motion update, before the picture is drawn.
// Outside fights, and above 120 Hz, the build 1 pacing (60 ticks, extra stereo pairs) is used.
// Lab findings: RE_NOTES.md "2026-11-28". Lab commands (sf6vr_cmd.txt): "smooth 0/1", "smoothextra 0/1" (half-frame posing).

#include <atomic>
#include <chrono>
#include <regex>
#include <string>
#include <vector>

#include <spdlog/spdlog.h>

#include "HookManager.hpp"
#include "sdk/RETypeDB.hpp"
#include "sdk/SceneManager.hpp"
#include "sdk/RETransform.hpp"
#include "sdk/REGameObject.hpp"
#include "sdk/REString.hpp"
#include "sdk/SystemArray.hpp"

namespace sf6vr {
struct Smooth {
    static Smooth& get() {
        static Smooth s{};
        return s;
    }

    std::atomic<bool> enabled{true};      // menu "Smooth motion"
    std::atomic<bool> fill_held{true};    // lab: pose the fighters at all (smoothfill 0 = only hold the fight update)
    // 1 Predict: every tick the fighters are posed at the tick's real time, extrapolated from the last two fight frames
    //   (no delay, can overshoot by a fraction of a frame where a move turns sharply).
    // 2 Blend: every tick posed between the last two fight frames at the tick's real time, shown one fight frame
    //   (16.7 ms) later than the fight logic, never overshoots.
    std::atomic<int> mode{1};
    std::atomic<bool> alt_lift{false};
    std::atomic<bool> alt_root{false};
    std::atomic<bool> alt_mod3{false}; // lift on ticks divisible by 3: tells "previous" from "next" tick    // lab "altlift 1": raise the fighters 0.6 m on even game ticks only (which eye is stale?)
    std::atomic<uint64_t> tick{0};        // game tick, set by VR.cpp (same count as the lab's)
    double frac{0.0};                     // fight time ahead of the last fight frame, in frames, for this tick
    std::atomic<bool> active{false};      // smooth pacing in use right now (fight running, headset 61..120 Hz)

    // ---- the fight update hook ----
    bool installed{false};
    std::atomic<uint64_t> flow_calls{0}, flow_held{0};
    std::chrono::steady_clock::time_point last_flow{};
    std::chrono::steady_clock::time_point last_call_time{};
    double credit{0.0};
    bool held_this_tick{false};

    void install() {
        if (installed) {
            return;
        }
        installed = true;
        auto t = sdk::find_type_definition("app.BattleFlow");
        auto m = t != nullptr ? t->get_method("Update") : nullptr;
        if (m == nullptr) {
            spdlog::error("[SF6VR] SMOOTH app.BattleFlow.Update not found: smooth motion off, build 1 pacing stays");
            enabled = false;
            return;
        }
        g_hookman.add(m,
            [this](std::vector<uintptr_t>&, std::vector<sdk::RETypeDefinition*>&, uintptr_t) {
                return on_flow_update() ? HookManager::PreHookResult::CALL_ORIGINAL : HookManager::PreHookResult::SKIP_ORIGINAL;
            },
            [](uintptr_t&, sdk::RETypeDefinition*, uintptr_t) {});
        spdlog::info("[SF6VR] SMOOTH hooked app.BattleFlow.Update (the fight's per-frame update)");
    }

    // true = run the fight frame this tick
    bool on_flow_update() {
        const auto now = std::chrono::steady_clock::now();
        ++flow_calls;
        last_flow = now;
        if (!active.load()) {
            credit = 0.0;
            last_call_time = now;
            return true;
        }
        // real-time credit: 60 fight frames a second. A long gap (load, pause) adds at most one frame.
        double dt = std::chrono::duration<double>(now - last_call_time).count();
        last_call_time = now;
        credit += std::min(dt * 60.0, 1.25);
        if (credit > 2.0) {
            credit = 2.0;
        }
        // Run when at least most of a frame is due; the 0.1 margin absorbs tick jitter at 72 (0.833 a tick) so the
        // pattern stays 5 of 6 instead of drifting.
        if (credit >= 0.9) {
            credit -= 1.0;
            frac = std::clamp(credit, 0.0, 1.0);
            return true;
        }
        frac = std::clamp(credit, 0.0, 1.0);
        held_this_tick = true;
        ++flow_held;
        return false;
    }

    bool fight_running() const {
        return last_flow.time_since_epoch().count() != 0 && std::chrono::steady_clock::now() - last_flow < std::chrono::milliseconds(300);
    }

    // ---- fighters: joints and root, last two real frames ----
    struct JointPose {
        Vector4f p{};
        glm::quat r{};
    };
    struct Fighter {
        ::RETransform* tr{};
        std::string name{};
        std::vector<::REJoint*> joints{};
        std::vector<JointPose> prev{}, cur{};
        Vector4f root_prev{}, root_cur{};
        int frames{0}; // real frames saved (2 needed)
    };
    std::vector<Fighter> fighters{};
    std::chrono::steady_clock::time_point last_find{};
    uint64_t filled{0}, skipped_teleport{0};
    double fill_us_sum{0.0};
    uint64_t fill_n{0};

    void find_fighters() {
        last_find = std::chrono::steady_clock::now();
        auto ctx = sdk::get_thread_context();
        auto scene = sdk::get_current_scene();
        static auto scene_t = sdk::find_type_definition("via.Scene");
        static auto motion_t = sdk::find_type_definition("via.motion.Motion");
        static auto comp_t = sdk::find_type_definition("via.Component");
        static auto go_t = sdk::find_type_definition("via.GameObject");
        static auto tr_t = sdk::find_type_definition("via.Transform");
        if (scene == nullptr || scene_t == nullptr || motion_t == nullptr || comp_t == nullptr || go_t == nullptr || tr_t == nullptr) {
            return;
        }
        static auto find_m = scene_t->get_method("findComponents(System.Type)");
        static auto go_m = comp_t->get_method("get_GameObject");
        static auto name_m = go_t->get_method("get_Name");
        static auto joints_m = tr_t->get_method("get_Joints");
        if (find_m == nullptr || go_m == nullptr || name_m == nullptr || joints_m == nullptr) {
            return;
        }
        const auto arr = find_m->call<sdk::SystemArray*>(ctx, scene, motion_t->get_runtime_type());
        if (arr == nullptr) {
            return;
        }
        static const std::regex body{R"(^esf\d{3}v\d{2}$)"}; // a fighter's body object, e.g. esf021v00 (the _00, _0_6 parts are props)
        std::vector<Fighter> found{};
        for (auto v : *arr) {
            if (v == nullptr) {
                continue;
            }
            auto go = go_m->call<::REGameObject*>(ctx, v);
            if (go == nullptr) {
                continue;
            }
            auto ns = name_m->call<::SystemString*>(ctx, go);
            const auto name = ns != nullptr ? utility::re_string::get_string(ns) : std::string{};
            if (!std::regex_match(name, body)) {
                continue;
            }
            auto tr = go->get_transform();
            if (tr == nullptr) {
                continue;
            }
            Fighter f{};
            f.tr = tr;
            f.name = name;
            // keep the pose buffers when the same fighter is found again
            for (auto& old : fighters) {
                if (old.tr == tr) {
                    f = std::move(old);
                    break;
                }
            }
            if (f.joints.empty()) {
                auto ja = joints_m->call<sdk::SystemArray*>(ctx, tr);
                if (ja != nullptr) {
                    for (auto j : *ja) {
                        f.joints.push_back((::REJoint*)j);
                    }
                }
                f.prev.assign(f.joints.size(), {});
                f.cur.assign(f.joints.size(), {});
                f.frames = 0;
            }
            found.push_back(std::move(f));
            if (found.size() >= 4) {
                break;
            }
        }
        if (found.size() != fighters.size()) {
            std::string names{};
            for (auto& f : found) {
                names += f.name + " (" + std::to_string(f.joints.size()) + " joints) ";
            }
            spdlog::info("[SF6VR] SMOOTH fighters: {}", found.empty() ? std::string{"none"} : names);
        }
        fighters = std::move(found);
    }

    // after the game's motion update of every tick (main thread)
    void on_update_motion() {
        static auto s_rep = std::chrono::steady_clock::now();
        if (const auto n = std::chrono::steady_clock::now(); n - s_rep > std::chrono::seconds(5)) {
            report(std::chrono::duration<double>(n - s_rep).count());
            s_rep = n;
        }
        const bool held = held_this_tick;
        held_this_tick = false;
        if (alt_lift.load()) {
            if (fighters.empty() || std::chrono::steady_clock::now() - last_find > std::chrono::seconds(2)) {
                find_fighters();
            }
            if (alt_root.load()) {
                // move the whole object (transform position) instead of joints: stale too?
                for (auto& f : fighters) {
                    if (f.frames == 0) { f.root_prev = sdk::get_transform_position(f.tr); f.frames = 1; }
                    auto p = f.root_prev;
                    if (alt_mod3.load() ? (tick.load() % 3 == 0) : (tick.load() % 2 == 0)) p.y += 0.6f;
                    sdk::set_transform_position(f.tr, p);
                }
                return;
            }
            if (alt_mod3.load() ? (tick.load() % 3 == 0) : (tick.load() % 2 == 0)) {
                for (auto& f : fighters) {
                    for (size_t i = 0; i < std::min<size_t>(2, f.joints.size()); ++i) {
                        auto p = sdk::get_joint_local_position(f.joints[i]);
                        p.y += 0.6f;
                        sdk::set_joint_local_position(f.joints[i], p);
                    }
                }
            }
            return;
        }
        if (!active.load() || !fill_held.load()) {
            if (!fighters.empty() && !fight_running()) {
                fighters.clear();
            }
            return;
        }
        if (fighters.empty() || std::chrono::steady_clock::now() - last_find > std::chrono::seconds(2)) {
            find_fighters();
        }
        const auto t0 = std::chrono::steady_clock::now();
        for (auto& f : fighters) {
            if (!held) {
                // a real fight frame: remember it
                std::swap(f.prev, f.cur);
                f.root_prev = f.root_cur;
                for (size_t i = 0; i < f.joints.size(); ++i) {
                    f.cur[i].p = sdk::get_joint_local_position(f.joints[i]);
                    f.cur[i].r = sdk::get_joint_local_rotation(f.joints[i]);
                }
                f.root_cur = sdk::get_transform_position(f.tr);
                f.frames = std::min(f.frames + 1, 2);
            }
            if (f.frames < 2) {
                continue;
            }
            // pose at this tick's real time: t along prev -> cur (t = 1 is the last fight frame)
            const float t = (float)(mode.load() == 2 ? frac : 1.0 + frac);
            if (std::abs(t - 1.0f) < 0.01f) {
                continue; // exactly the fight frame the game already posed
            }
            const auto d = f.root_cur - f.root_prev;
            if (glm::length(Vector3f{d}) > 0.75f) {
                ++skipped_teleport; // a jump cut (round start, a throw's warp): don't guess
                continue;
            }
            Vector4f root = f.root_prev + d * t;
            root.w = f.root_cur.w;
            sdk::set_transform_position(f.tr, root);
            for (size_t i = 0; i < f.joints.size(); ++i) {
                const auto& a = f.prev[i];
                const auto& b = f.cur[i];
                Vector4f p = a.p + (b.p - a.p) * t;
                p.w = b.p.w;
                glm::quat qa = a.r;
                if (glm::dot(qa, b.r) < 0.0f) {
                    qa = -qa;
                }
                glm::quat q = glm::normalize(qa + (b.r - qa) * t);
                sdk::set_joint_local_position(f.joints[i], p);
                sdk::set_joint_local_rotation(f.joints[i], q);
            }
            ++filled;
        }
        {
            fill_us_sum += std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count();
            ++fill_n;
        }
    }

    // lab "redirty 1": before the right eye's pass, write the fighters' root and joints back unchanged so the engine sees them as
    // changed again (does the right eye then get this tick's pose?)
    std::atomic<int> redirty{0};
    void before_second_eye() {
        const int r = redirty.load();
        if (r == 0) {
            return;
        }
        for (auto& f : fighters) {
            const auto p = sdk::get_transform_position(f.tr);
            sdk::set_transform_position(f.tr, p);
            if (r >= 2) {
                for (auto j : f.joints) {
                    sdk::set_joint_local_position(j, sdk::get_joint_local_position(j));
                    sdk::set_joint_local_rotation(j, sdk::get_joint_local_rotation(j));
                }
            }
        }
    }

    // 5 s report line (from the lab's report)
    void report(double span) {
        static uint64_t s_calls{0}, s_held{0}, s_filled{0};
        const auto c = flow_calls.load(), h = flow_held.load();
        if (c == s_calls) {
            return;
        }
        spdlog::info("[SF6VR] SMOOTH {}: fight updates {:.1f}/s run, {:.1f}/s held; poses {:.1f}/s (mode {}) ({:.3f} ms each), {} fighters, jump cuts skipped {}",
            active.load() ? "on" : "off", (double)((c - s_calls) - (h - s_held)) / span, (double)(h - s_held) / span,
            (double)(filled - s_filled) / span, mode.load() == 2 ? "Blend" : "Predict", fill_n > 0 ? fill_us_sum / fill_n / 1000.0 : 0.0, fighters.size(), skipped_teleport);
        s_calls = c; s_held = h; s_filled = filled;
        fill_us_sum = 0.0; fill_n = 0;
    }
};
}
