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

#include <map>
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
#include "sdk/ManagedObject.hpp"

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
    std::atomic<bool> alt_mod3{false};
    std::atomic<bool> alt_ramp{false}; // altlift 5: whole fighter climbs 5 cm every tick // lift on ticks divisible by 3: tells "previous" from "next" tick    // lab "altlift 1": raise the fighters 0.6 m on even game ticks only (which eye is stale?)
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
        flow_method = m;
        g_hookman.add(m,
            [this](std::vector<uintptr_t>& args, std::vector<sdk::RETypeDefinition*>&, uintptr_t) {
                if (args.size() >= 2) {
                    flow_this = (void*)args[1];
                }
                last_ran = on_flow_update();
                return last_ran ? HookManager::PreHookResult::CALL_ORIGINAL : HookManager::PreHookResult::SKIP_ORIGINAL;
            },
            [this](uintptr_t&, sdk::RETypeDefinition*, uintptr_t) { after_flow_update(); });
        spdlog::info("[SF6VR] SMOOTH hooked app.BattleFlow.Update (the fight's per-frame update)");
    }

    // ---- catch-up (build 25, not verified in a headset or on RigB) ----
    // In World Tour street fights (Metro City) the game ticks below 60 a second in VR (RigA 2026-12-04: 36-43 ticks, so the
    // fight ran at 60-70 % speed: one fight frame per tick). When the real-time credit says the fight is a frame or more
    // behind after this tick's fight frame, the fight update runs once more on the same tick (at most 2 fight frames a tick,
    // so full speed down to 30 ticks a second). Setting fight_catchup (sf6vr.ini), lab "catchup 0|1".
    std::atomic<bool> catchup{true};
    std::atomic<uint64_t> flow_extra{0};
    sdk::REMethodDefinition* flow_method{nullptr};
    void* flow_this{nullptr};
    bool last_ran{false};
    bool in_extra{false};

    void after_flow_update() {
        if (in_extra || !last_ran || !catchup.load() || flow_method == nullptr || flow_this == nullptr) {
            return;
        }
        if (credit < 0.9) {
            return;
        }
        credit -= 1.0;
        frac = 0.0; // two fight frames this tick: no half-frame guess
        in_extra = true;
        flow_method->call<void*>(sdk::get_thread_context(), flow_this);
        in_extra = false;
        ++flow_extra;
    }

    // true = run the fight frame this tick
    bool on_flow_update() {
        if (in_extra) {
            return true; // the catch-up call itself
        }
        const auto now = std::chrono::steady_clock::now();
        ++flow_calls;
        last_flow = now;
        const bool catching_up = catchup.load();
        if (!active.load() && !catching_up) {
            credit = 0.0;
            last_call_time = now;
            return true;
        }
        // real-time credit: 60 fight frames a second. A long gap (load, pause) adds at most one frame (2.5 with catch-up,
        // so 30-60 ticks a second can still owe two frames a tick).
        double dt = std::chrono::duration<double>(now - last_call_time).count();
        last_call_time = now;
        credit += std::min(dt * 60.0, catching_up ? 2.5 : 1.25);
        const double cap = catching_up ? 3.0 : 2.0;
        if (credit > cap) {
            credit = cap;
        }
        if (!active.load()) {
            // build 1 pacing (60 ticks): never hold, only count for catch-up
            credit = std::max(credit - 1.0, -1.0);
            frac = 0.0;
            return true;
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
                    if (alt_ramp.load()) p.y += 0.05f * (float)(tick.load() % 20); // steady climb, 5 cm a tick, wraps every 20
                    else if (alt_mod3.load() ? (tick.load() % 3 == 0) : (tick.load() % 2 == 0)) p.y += 0.6f;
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

    // ---- right eye: joint palette parity (OPUS_MESH_SUBMIT.md). Each fighter via.render.Mesh has a joint block blk = [mesh+0xf8];
    // [blk+0x10] picks which half of the joint palette is drawn and flips on every BeginRendering. The right eye's extra
    // BeginRendering flips it back to last tick's half. "eyefix 1": save it at the start of the tick, write it back before the
    // right eye's pass. "eyelog N": log the fields for N passes.
    std::atomic<int> eye_fix{5}; // 5 = build 8 eye sync (default), 0 = off; 1-4 lab variants
    std::atomic<int> eye_log{0};
    struct MeshPar { uintptr_t mesh{}; uint32_t saved{}; uint32_t saved18{}; uint32_t left2bc{}, left2c0{}; uint32_t left130{}, left150{}; };
    std::atomic<int> sync_extra{0}; // lab "syncx <mask>" (build 15): 1 = also sync mesh+0x130, 2 = mesh+0x150 (MESHDIFF found both change per pass)
    std::vector<MeshPar> meshes{};
    std::chrono::steady_clock::time_point last_mesh_find{};
    // Lab "meshdiff N" (build 15, leaf flicker): for N ticks, copy the first 0x600 bytes of every kept mesh after the tick's first
    // BeginRendering and compare them after the second (before the eye sync writes back); log which offsets differ, and in how
    // many meshes. Read only. Finds per-pass fields other than +0x2bc/+0x2c0.
    std::atomic<int> alpha_test{-1}; // lab "alphatest n": -1 leave the game alone
    uint64_t alpha_set{0};
    std::atomic<int> mesh_diff{0};
    std::vector<std::array<uint8_t, 0x600>> diff_copy{};
    std::map<uint32_t, uint32_t> diff_hist{};
    uint32_t diff_meshes{0}, diff_ticks{0};

    void find_meshes() {
        last_mesh_find = std::chrono::steady_clock::now();
        meshes.clear();
        // every via.render.Mesh in the scene whose GameObject name starts with "esf" (fighters and their parts)
        auto ctx = sdk::get_thread_context();
        auto scene = sdk::get_current_scene();
        static auto scene_t = sdk::find_type_definition("via.Scene");
        static auto mesh_t = sdk::find_type_definition("via.render.Mesh");
        static auto comp_t = sdk::find_type_definition("via.Component");
        static auto go_t = sdk::find_type_definition("via.GameObject");
        if (scene == nullptr || scene_t == nullptr || mesh_t == nullptr || comp_t == nullptr || go_t == nullptr) {
            spdlog::info("[SF6LAB] EYELOG mesh types missing (mesh type {})", mesh_t != nullptr);
            return;
        }
        static auto find_m = scene_t->get_method("findComponents(System.Type)");
        static auto go_m = comp_t->get_method("get_GameObject");
        static auto name_m = go_t->get_method("get_Name");
        const auto arr = find_m->call<sdk::SystemArray*>(ctx, scene, mesh_t->get_runtime_type());
        size_t total = 0;
        if (arr != nullptr) {
            for (auto c : *arr) {
                if (c == nullptr) continue;
                ++total;
                auto go = go_m->call<::REGameObject*>(ctx, c);
                auto ns = go != nullptr ? name_m->call<::SystemString*>(ctx, go) : nullptr;
                const auto name = ns != nullptr ? utility::re_string::get_string(ns) : std::string{};
                if (eye_fix.load() == 5 || name.rfind("esf", 0) == 0) meshes.push_back({(uintptr_t)c, 0});
                // lab "alphatest n" (leaf flicker): 1 = every mesh, 2 = meshes named *tree* get set_ForceAlphaTest(true); 0 = false
                if (const int at = alpha_test.load(); at >= 0) {
                    static auto fat = mesh_t->get_method("set_ForceAlphaTest");
                    if (fat != nullptr && (at != 2 || name.find("tree") != std::string::npos)) {
                        fat->call<void*>(ctx, c, at != 0);
                        ++alpha_set;
                    }
                }
            }
        }
        static size_t s_last = 999999;
        if (meshes.size() != s_last) {
            s_last = meshes.size();
            spdlog::info("[SF6VR] EYESYNC {} via.render.Mesh in the scene, {} kept", total, meshes.size());
        }
    }

    void log_meshes(const char* where) {
        if (eye_log.load() <= 0) return;
        --eye_log;
        std::string out{};
        for (size_t i = 0; i < meshes.size() && i < 4; ++i) {
            const auto m = meshes[i].mesh;
            const auto blk = *(uintptr_t*)(m + 0xf8);
            out += fmt::format("[mesh {:x} +167={} blk {:x} +10={} +18={} +2bc={:x} +2c0={:x}] ", m, *(uint8_t*)(m + 0x167), blk,
                blk ? *(uint32_t*)(blk + 0x10) : 0, blk ? *(uint32_t*)(blk + 0x18) : 0, *(uint32_t*)(m + 0x2bc), *(uint32_t*)(m + 0x2c0));
        }
        spdlog::info("[SF6LAB] EYELOG {} tick {} meshes {}: {}", where, tick.load(), meshes.size(), out);
    }

    // Build 8 eye sync: every via.render.Mesh's joint palette offset (mesh+0x2bc, +0x2c0) is chosen anew by every BeginRendering, from
    // one of two halves; the first BeginRendering of a tick picks the half holding this tick's matrices, every later one (the right
    // eye, extra pairs) the other half = last tick. So: after the tick's first BeginRendering remember each mesh's offsets, after
    // every later BeginRendering of the same tick write them back. Lab proof: RE_NOTES 2026-11-28 "eye fix".
    bool first_br{true};
    double find_us_sum{0.0};
    uint64_t find_n{0};
    double sync_us_sum{0.0};
    uint64_t sync_n{0}, sync_writes{0};
    void mesh_diff_pass(bool first) {
        if (mesh_diff.load() <= 0) return;
        if (first) {
            diff_copy.resize(meshes.size());
            for (size_t i = 0; i < meshes.size(); ++i) memcpy(diff_copy[i].data(), (void*)meshes[i].mesh, 0x600);
            return;
        }
        if (diff_copy.size() != meshes.size()) return;
        for (size_t i = 0; i < meshes.size(); ++i) {
            const auto* now = (const uint8_t*)meshes[i].mesh;
            bool any = false;
            for (uint32_t o = 0; o < 0x600; o += 4) {
                if (memcmp(now + o, diff_copy[i].data() + o, 4) != 0) { ++diff_hist[o]; any = true; }
            }
            if (any) ++diff_meshes;
        }
        ++diff_ticks;
        diff_copy.clear();
        if (--mesh_diff == 0) {
            std::vector<std::pair<uint32_t, uint32_t>> v(diff_hist.begin(), diff_hist.end());
            std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.second > b.second; });
            std::string out{};
            for (size_t i = 0; i < v.size() && i < 40; ++i) out += fmt::format(" +{:x}:{}", v[i].first, v[i].second);
            spdlog::info("[SF6LAB] MESHDIFF {} ticks, {} meshes, {} mesh-passes changed between the first and second BeginRendering:{}",
                diff_ticks, meshes.size(), diff_meshes, out);
            diff_hist.clear(); diff_meshes = 0; diff_ticks = 0;
        }
    }

    void on_begin_rendering_post() {
        mesh_diff_pass(first_br);
        if (eye_fix.load() != 5) return;
        const auto t0 = std::chrono::steady_clock::now();
        if (first_br) {
            first_br = false;
            const int x = sync_extra.load();
            for (auto& mp : meshes) {
                mp.left2bc = *(uint32_t*)(mp.mesh + 0x2bc);
                mp.left2c0 = *(uint32_t*)(mp.mesh + 0x2c0);
                if (x & 1) mp.left130 = *(uint32_t*)(mp.mesh + 0x130);
                if (x & 2) mp.left150 = *(uint32_t*)(mp.mesh + 0x150);
            }
        } else {
            const int x = sync_extra.load();
            for (auto& mp : meshes) {
                *(uint32_t*)(mp.mesh + 0x2bc) = mp.left2bc;
                *(uint32_t*)(mp.mesh + 0x2c0) = mp.left2c0;
                if (x & 1) *(uint32_t*)(mp.mesh + 0x130) = mp.left130;
                if (x & 2) *(uint32_t*)(mp.mesh + 0x150) = mp.left150;
            }
            ++sync_writes;
        }
        sync_us_sum += std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count();
        ++sync_n;
    }

    // start of each game tick (before the left eye's BeginRendering)
    void on_tick_start() {
        first_br = true;
        if (eye_fix.load() == 0 && eye_log.load() <= 0) return;
        if (eye_fix.load() == 5) {
            const auto t0 = std::chrono::steady_clock::now();
            find_meshes(); // every tick: never keep a pointer to a mesh the game may have freed
            find_us_sum += std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count();
            ++find_n;
            static auto s_rep = std::chrono::steady_clock::now();
            if (const auto n = std::chrono::steady_clock::now(); n - s_rep > std::chrono::seconds(5)) {
                s_rep = n;
                spdlog::info("[SF6VR] EYESYNC {} meshes, mesh list {:.3f} ms a tick, sync {:.3f} ms a pass, {} later passes fixed",
                    meshes.size(), find_n ? find_us_sum / find_n / 1000.0 : 0.0, sync_n ? sync_us_sum / sync_n / 1000.0 : 0.0, sync_writes);
                find_us_sum = 0; find_n = 0; sync_us_sum = 0; sync_n = 0; sync_writes = 0;
            }
            return;
        }
        if (meshes.empty() || std::chrono::steady_clock::now() - last_mesh_find > std::chrono::seconds(2)) find_meshes();
        for (auto& mp : meshes) {
            const auto blk = *(uintptr_t*)(mp.mesh + 0xf8);
            mp.saved = blk ? *(uint32_t*)(blk + 0x10) : 0;
            mp.saved18 = blk ? *(uint32_t*)(blk + 0x18) : 0;
        }
        log_meshes("tick start");
    }

    // right before the right eye's pass (inside on_end_rendering)
    void before_right_eye() {
        log_meshes("before right");
        const int fx = eye_fix.load();
        if (fx == 0) return;
        for (auto& mp : meshes) {
            mp.left2bc = *(uint32_t*)(mp.mesh + 0x2bc);
            mp.left2c0 = *(uint32_t*)(mp.mesh + 0x2c0);
            const auto blk = *(uintptr_t*)(mp.mesh + 0xf8);
            if (blk == 0) continue;
            if (fx == 1 || fx == 3) *(uint32_t*)(blk + 0x10) = mp.saved;
            if (fx == 2) *(uint32_t*)(blk + 0x10) ^= 1;
            if (fx == 3) *(uint32_t*)(blk + 0x18) = mp.saved18;
        }
    }

    // right after the right eye's BeginRendering (fix 4): use the left eye's palette offsets
    void after_right_begin() {
        if (eye_fix.load() != 4) return;
        for (auto& mp : meshes) {
            *(uint32_t*)(mp.mesh + 0x2bc) = mp.left2bc;
            *(uint32_t*)(mp.mesh + 0x2c0) = mp.left2c0;
        }
        log_meshes("after right begin");
    }

    // 5 s report line (from the lab's report)
    void report(double span) {
        static uint64_t s_calls{0}, s_held{0}, s_filled{0}, s_extra{0};
        const auto c = flow_calls.load(), h = flow_held.load(), x = flow_extra.load();
        if (c == s_calls) {
            return;
        }
        spdlog::info("[SF6VR] SMOOTH {}: fight updates {:.1f}/s run, {:.1f}/s held; poses {:.1f}/s (mode {}) ({:.3f} ms each), {} fighters, jump cuts skipped {}",
            active.load() ? "on" : "off", (double)((c - s_calls) - (h - s_held)) / span, (double)(h - s_held) / span,
            (double)(filled - s_filled) / span, mode.load() == 2 ? "Blend" : "Predict", fill_n > 0 ? fill_us_sum / fill_n / 1000.0 : 0.0, fighters.size(), skipped_teleport);
        spdlog::info("[SF6VR] CATCHUP {}: extra fight updates {:.1f}/s (fight frames {:.1f}/s in all)", catchup.load() ? "on" : "off",
            (double)(x - s_extra) / span, (double)((c - s_calls) - (h - s_held) + (x - s_extra)) / span);
        s_calls = c; s_held = h; s_filled = filled; s_extra = x;
        fill_us_sum = 0.0; fill_n = 0;
    }
};
}
