#pragma once

// SF6VR lab: feasibility of in-between frames (Steve chose this 2026-11-27). Question 1: does a render pass without a game tick
// (our extra stereo pair) read the fighters' joint world matrices at render time? If moving them before that pass moves the fighters
// in its picture, the mod can draw in-between poses by blending the last two ticks' joint matrices. Lab commands (sf6vr_cmd.txt):
//   fighters        find motion components with many joints, log them, keep the two biggest as the fighters
//   lift <m>        on extra pairs only, raise the fighters' joints by <m> metres (restored after the pair); "lift 0" off
//   snapextra       snapshot the next extra pair (both eyes)
// Off unless commanded; nothing here runs in normal play.

#include <array>
#include <atomic>
#include <string>
#include <vector>

#include <spdlog/spdlog.h>

#include "sdk/RETypeDB.hpp"
#include "sdk/SceneManager.hpp"
#include "sdk/RETransform.hpp"
#include "sdk/REGameObject.hpp"
#include "sdk/SystemArray.hpp"
#include <algorithm>

namespace sf6vr {
struct Interp {
    static Interp& get() {
        static Interp i{};
        return i;
    }

    std::atomic<bool> want_find{false};
    std::atomic<float> lift_m{0.0f};
    std::vector<::RETransform*> fighters{};
    std::vector<std::vector<Matrix4x4f>> saved{};
    bool applied{false};
    uint64_t lifted_passes{0};

    static int joint_count(::RETransform* t) {
        if (t == nullptr) {
            return 0;
        }
        static auto tr_t = sdk::find_type_definition("via.Transform");
        static auto get_joints = tr_t != nullptr ? tr_t->get_method("get_Joints") : nullptr;
        if (get_joints == nullptr) {
            return 0;
        }
        auto arr = get_joints->call<sdk::SystemArray*>(sdk::get_thread_context(), t);
        return arr != nullptr ? (int)arr->size() : 0;
    }

    // gate test: move each kept object's transform (whole object) on extra pairs, through via.Transform get/set_Position
    std::vector<Vector4f> saved_pos{};
    void move_objects(float dy, bool restore_old) {
        static auto tr_t = sdk::find_type_definition("via.Transform");
        static auto getp = tr_t->get_method("get_Position");
        static auto setp = tr_t->get_method("set_Position");
        if (getp == nullptr || setp == nullptr) {
            return;
        }
        auto ctx = sdk::get_thread_context();
        if (!restore_old) {
            saved_pos.assign(fighters.size(), {});
        }
        for (size_t i = 0; i < fighters.size(); ++i) {
            if (restore_old) {
                Vector4f p = saved_pos[i];
                setp->call<void*>(ctx, fighters[i], &p);
            } else {
                Vector4f p{};
                p = sdk::get_transform_position(fighters[i]);
                saved_pos[i] = p;
                Vector4f q = p;
                q.y += dy;
                setp->call<void*>(ctx, fighters[i], &q);
            }
        }
    }

    // main thread (game tick)
    void find() {
        want_find = false;
        fighters.clear();
        auto ctx = sdk::get_thread_context();
        auto scene = sdk::get_current_scene();
        static auto scene_t = sdk::find_type_definition("via.Scene");
        static auto motion_t = sdk::find_type_definition("via.motion.Motion");
        static auto comp_t = sdk::find_type_definition("via.Component");
        if (scene == nullptr || scene_t == nullptr || motion_t == nullptr || comp_t == nullptr) {
            spdlog::error("[SF6LAB] INTERP fighters: scene or types missing");
            return;
        }
        static auto find_m = scene_t->get_method("findComponents(System.Type)");
        static auto go_m = comp_t->get_method("get_GameObject");
        if (find_m == nullptr || go_m == nullptr) {
            spdlog::error("[SF6LAB] INTERP fighters: findComponents or get_GameObject missing");
            return;
        }
        const auto arr = find_m->call<sdk::SystemArray*>(ctx, scene, motion_t->get_runtime_type());
        if (arr == nullptr) {
            spdlog::info("[SF6LAB] INTERP fighters: no motion components");
            return;
        }
        std::vector<std::pair<int, ::RETransform*>> all{};
        for (auto v : *arr) {
            if (v == nullptr) {
                continue;
            }
            auto go = go_m->call<::REGameObject*>(ctx, v);
            auto tr = go != nullptr ? go->get_transform() : nullptr;
            if (tr == nullptr) {
                continue;
            }
            const int n = joint_count(tr);
            all.emplace_back(n, tr);
            if (n >= 50) {
                spdlog::info("[SF6LAB] INTERP motion object with {} joints (transform {:x})", n, (uintptr_t)tr);
            }
        }
        std::sort(all.begin(), all.end(), [](auto& a, auto& b) { return a.first > b.first; });
        // gate test: lift every motion object with joints (fighters and the crowd), so any visible one answers the question
        std::string counts{};
        for (size_t i = 0; i < all.size(); ++i) {
            if (i < 12) counts += std::to_string(all[i].first) + " ";
            if (all[i].first > 0 && fighters.size() < 64) {
                fighters.push_back(all[i].second);
            }
        }
        spdlog::info("[SF6LAB] INTERP {} motion objects (joint counts, biggest first: {}), {} kept for the lift test", all.size(), counts, fighters.size());
    }

    // before the extra pair's render passes (main thread, inside on_end_rendering)
    void apply_lift() {
        const float m = lift_m.load();
        if (m == 0.0f || fighters.empty() || applied) {
            return;
        }
        move_objects(m, false);
        applied = true;
        ++lifted_passes;
    }

    // after the extra pair
    void restore() {
        if (!applied) {
            return;
        }
        move_objects(0.0f, true);
        applied = false;
    }
};
}
