#define NOMINMAX

#include <fstream>
#include <sstream>
#include <imgui.h>
#include <imgui_internal.h>
#include <glm/gtx/transform.hpp>

#include <sdk/TDBVer.hpp>
#include <reframework/API.hpp>
#include <sdk/GameIdentity.hpp>

#ifdef REFRAMEWORK_UNIVERSAL
#include "sdk/regenny/re9/via/Window.hpp"
#include "sdk/regenny/re9/via/SceneView.hpp"
#include <sdk/ViaDispatch.hpp>
#else
#if TDB_VER >= 83
#include "sdk/regenny/re9/via/Window.hpp"
#include "sdk/regenny/re9/via/SceneView.hpp"
#elif TDB_VER <= 49
#include "sdk/regenny/re7/via/Window.hpp"
#include "sdk/regenny/re7/via/SceneView.hpp"
#elif TDB_VER < 69
#include "sdk/regenny/re3/via/Window.hpp"
#include "sdk/regenny/re3/via/SceneView.hpp"
#elif TDB_VER == 69
#include "sdk/regenny/re8/via/Window.hpp"
#include "sdk/regenny/re8/via/SceneView.hpp"
#elif TDB_VER == 70
#include "sdk/regenny/re2_tdb70/via/Window.hpp"
#include "sdk/regenny/re2_tdb70/via/SceneView.hpp"
#elif TDB_VER >= 71
#ifdef SF6
#include "sdk/regenny/sf6/via/Window.hpp"
#include "sdk/regenny/sf6/via/SceneView.hpp"
#elif defined(RE4)
#include "sdk/regenny/re4/via/Window.hpp"
#include "sdk/regenny/re4/via/SceneView.hpp"
#elif defined(DD2) || TDB_VER >= 74
#include "sdk/regenny/dd2/via/Window.hpp"
#include "sdk/regenny/dd2/via/SceneView.hpp"
#else
#include "sdk/regenny/mhrise_tdb71/via/Window.hpp"
#include "sdk/regenny/mhrise_tdb71/via/SceneView.hpp"
#endif
#endif
#endif

#include "sdk/Math.hpp"
#include "sdk/SceneManager.hpp"
#include "sdk/RETypeDB.hpp"
#include "sdk/Renderer.hpp"
#include "sdk/Application.hpp"
#include "sdk/Renderer.hpp"
#include "sdk/REMath.hpp"
#include "sdk/REGameObject.hpp"

#include "utility/Scan.hpp"
#include "utility/FunctionHook.hpp"
#include "utility/Module.hpp"
#include "utility/Memory.hpp"
#include <utility/String.hpp>

#include "Hooks.hpp"
#include <glm/gtx/euler_angles.hpp>
#include "vr/SF6Lab.hpp" // SF6VR feasibility lab
#include "../SF6Startup.hpp"
#include "vr/SF6Online.hpp"
#include "vr/SF6Menu.hpp"
#include "vr/SF6MenuFont.hpp"

// SF6VR build 11: last time a result screen GUI drew; win screen filter state
static std::chrono::steady_clock::time_point g_sf6_result_seen{};
static bool g_sf6_win_filter_off{false};

// SF6VR build 14: Fight camera = Steady. A "rope with slack" on the game camera: the view stays put while the fight camera
// pans or zooms a little and only follows the part of a move beyond the slack; camera cuts (big jumps) are taken at once.
// The game's own camera is never changed (restore still uses the real pose); only the pose the headset view and HUD use.
static Vector4f g_sf6_steady_pos{};
static glm::quat g_sf6_steady_rot{1.0f, 0.0f, 0.0f, 0.0f};
static bool g_sf6_steady_init{false};
static constexpr float SF6_STEADY_SLACK_M = 0.5f, SF6_STEADY_SLACK_DEG = 8.0f, SF6_STEADY_CUT_M = 2.0f, SF6_STEADY_CUT_DEG = 35.0f;

static bool sf6_steady_on() {
    return sdk::GameIdentity::get().is_sf6() && sf6vr::Menu::get().s.fight_camera == 1;
}

static void sf6_steady_update(const Vector4f& pos, const glm::quat& rot) {
    if (!sf6_steady_on()) {
        g_sf6_steady_init = false;
        return;
    }
    if (!g_sf6_steady_init) {
        g_sf6_steady_pos = pos;
        g_sf6_steady_rot = rot;
        g_sf6_steady_init = true;
        return;
    }
    Vector3f delta = Vector3f{pos} - Vector3f{g_sf6_steady_pos};
    const float d = glm::length(delta);
    const float ang = glm::degrees(glm::angle(glm::normalize(glm::inverse(g_sf6_steady_rot) * rot)));
    static uint32_t cuts = 0;
    if (d > SF6_STEADY_CUT_M || ang > SF6_STEADY_CUT_DEG) {
        g_sf6_steady_pos = pos;
        g_sf6_steady_rot = rot;
        if ((++cuts % 50) == 1) {
            spdlog::info("[SF6VR] STEADY camera cut taken ({:.2f} m, {:.1f} deg), {} so far", d, ang, cuts);
        }
        return;
    }
    if (d > SF6_STEADY_SLACK_M) {
        const Vector3f follow = delta * (1.0f - SF6_STEADY_SLACK_M / d);
        g_sf6_steady_pos = Vector4f{Vector3f{g_sf6_steady_pos} + follow, 1.0f};
    }
    if (ang > SF6_STEADY_SLACK_DEG) {
        g_sf6_steady_rot = glm::normalize(glm::slerp(g_sf6_steady_rot, rot, 1.0f - SF6_STEADY_SLACK_DEG / ang));
    }
    g_sf6_steady_pos.w = 1.0f;
}
// SF6VR build 12: Fighter size, as the factor for the eye offsets and head movement (1 / size; 1 outside SF6)
static float sf6_world_scale_factor() {
    if (!sdk::GameIdentity::get().is_sf6()) {
        return 1.0f;
    }
    const auto size = std::clamp(sf6vr::Menu::get().s.world_scale, 0.3f, 4.0f);
    static float logged = -1.0f;
    if (size != logged) {
        logged = size;
        spdlog::info("[SF6VR] FIGHTERSIZE {:.0f}% (eye offsets and head movement x{:.3f})", size * 100.0f, 1.0f / size);
    }
    return 1.0f / size;
}

#include "vr/SF6Smooth.hpp"
#include "utility/Registry.hpp"
#include "utility/ScopeGuard.hpp"

#include "FirstPerson.hpp"
#include "ManualFlashlight.hpp"
#include "VR.hpp"

bool inside_on_end = false;
uint32_t actual_frame_count = 0;

thread_local bool inside_gui_draw = false;

std::shared_ptr<VR>& VR::get() {
    static auto inst = std::make_shared<VR>();
    return inst;
}

std::unique_ptr<FunctionHook> g_input_hook{};
std::unique_ptr<FunctionHook> g_projection_matrix_hook2{};
std::unique_ptr<FunctionHook> g_overlay_draw_hook{};
std::unique_ptr<FunctionHook> g_post_effect_draw_hook{};
std::unique_ptr<FunctionHook> g_wwise_listener_update_hook{};
//std::unique_ptr<FunctionHook> g_get_sharpness_hook{};

#ifndef REFRAMEWORK_UNIVERSAL
#if TDB_VER <= 49
std::optional<regenny::via::Size> g_previous_size{};
#endif
#else
std::optional<regenny::via::Size> g_previous_size{};
#endif

// Purpose: spoof the render target size to the size of the HMD displays
void VR::on_view_get_size(REManagedObject* scene_view, float* result) {
    // There are some very dumb optimizations that cause set_DisplayType
    // to go through this hook. This function is actually something like "updateSceneView"
    static thread_local bool already_inside = false;

    if (already_inside) {
        return;
    }

    already_inside = true;

    utility::ScopeGuard _{ [&]() { already_inside = false; } };

    const auto& gi = sdk::GameIdentity::get();

    if (!g_framework->is_ready()) {
        return;
    }

    if (!get_runtime()->loaded) {
        return;
    }

    if (m_disable_backbuffer_size_override) {
        return;
    }

    void* window = sdk::via::sv_window(scene_view);

    static auto via_scene_view = sdk::find_type_definition("via.SceneView");
    static auto set_display_type_method = via_scene_view != nullptr ? via_scene_view->get_method("set_DisplayType") : nullptr;

    // Force the display to stretch to the window size
    if (set_display_type_method != nullptr) {
        set_display_type_method->call(sdk::get_thread_context(), scene_view, via::DisplayType::Fit);
    } else {
        if (!gi.is_re7() || gi.tdb_ver() <= 49) {
            static auto is_sunbreak = utility::get_module_path(utility::get_executable())->find("MHRiseSunbreakDemo") != std::string::npos;

            if (is_sunbreak) {
                *(int32_t*)((uintptr_t)scene_view + sdk::via::sv_display_type_offset() + 4) = (int32_t)regenny::via::DisplayType::Fit;
            } else {
                sdk::via::sv_display_type(scene_view) = (int32_t)regenny::via::DisplayType::Fit;
            }
        } else {
            *(int32_t*)((uintptr_t)scene_view + sdk::via::sv_display_type_offset() + 4) = (int32_t)regenny::via::DisplayType::Fit;
        }
    }

    auto wanted_width = 0.0f;
    auto wanted_height = 0.0f;

    // Set the window size, which will increase the size of the backbuffer
    if (window != nullptr) {
        static const auto is_gng = utility::get_module_path(utility::get_executable())->find("makaimura_GG_RE.exe") != std::string::npos;

        auto& window_width = is_gng ? *(uint32_t*)((uintptr_t)window + 0x48) : sdk::via::window_width(window);
        auto& window_height = is_gng ? *(uint32_t*)((uintptr_t)window + 0x4C) : sdk::via::window_height(window);

        if (is_hmd_active()) {
            if (!g_previous_size) {
                g_previous_size = regenny::via::Size{ (float)sdk::via::window_width(window), (float)sdk::via::window_height(window) };
            }

            window_width = get_hmd_width();
            window_height = get_hmd_height();

            {
                // SF6VR: ResizeBuffers gets this size (D3D12Hook.cpp)
                extern std::atomic<uint32_t> g_sf6vr_forced_backbuffer_w;
                extern std::atomic<uint32_t> g_sf6vr_forced_backbuffer_h;
            }

            if (m_is_d3d12 && m_d3d12.is_initialized()) {
                const auto& backbuffer_size = m_d3d12.get_backbuffer_size();

                if (backbuffer_size[0] > 0 && backbuffer_size[1] > 0) {
                    if (std::abs((int)backbuffer_size[0] - (int)window_width) > 50 || std::abs((int)backbuffer_size[1] - (int)window_height) > 50) {
                        const auto now = get_game_frame_count();

                        if (!m_backbuffer_inconsistency) {
                            m_backbuffer_inconsistency_start = now;
                            m_backbuffer_inconsistency = true;
                        }

                        const auto is_true_inconsistency = (now - m_backbuffer_inconsistency_start) >= 5;

                        if (is_true_inconsistency) {
                            // Force a reset of the backbuffer size
                            window_width = get_hmd_width() + 1;
                            window_height = get_hmd_height() + 1;

                            // SF6VR: the game only resizes its swap chain when it sees WM_SIZE; nudge it (at most every 2 s),
                            // and D3D12Hook::resize_buffers hands it the headset's size.
                            {
                                static auto s_last_nudge = std::chrono::steady_clock::now() - std::chrono::seconds(10);
                                const auto now_nudge = std::chrono::steady_clock::now();
                                if (now_nudge - s_last_nudge >= std::chrono::seconds(2)) {
                                    s_last_nudge = now_nudge;
                                    if (auto hwnd = g_framework->get_window(); hwnd != nullptr) {
                                        // the eye size, not the window's: the game ignores a WM_SIZE that changes nothing
                                        PostMessage(hwnd, WM_SIZE, SIZE_RESTORED, MAKELPARAM(get_hmd_width(), get_hmd_height()));
                                        spdlog::info("[SF6VR] EYESIZE back buffer {}x{}, headset {}x{}: WM_SIZE sent to make the game resize",
                                            backbuffer_size[0], backbuffer_size[1], get_hmd_width(), get_hmd_height());
                                        static int s_nudges = 0;
                                        if (++s_nudges == 3) {
                                            auto& menu = sf6vr::Menu::get();
                                            menu.notice = "The game's picture size changed (new Resolution or first start). It is stretched to fit for now: restart the game once for full sharpness.";
                                            menu.set_open(true, "the game's picture size is wrong: restart notice");
                                            spdlog::warn("[SF6VR] EYESIZE the game kept a {}x{} picture: the menu asks the player to restart the game once",
                                                backbuffer_size[0], backbuffer_size[1]);
                                        }
                                    }
                                }
                            }

                            // SF6VR: rate-limited. On SF6 this fires thousands of times a second (400 MB of log in minutes).
                            static uint64_t s_inconsistency_logs = 0;
                            if (++s_inconsistency_logs <= 5 || s_inconsistency_logs % 100000 == 0) {
                                spdlog::info("[VR] Previous backbuffer size: {}x{} (message {})", backbuffer_size[0], backbuffer_size[1], s_inconsistency_logs);
                                spdlog::info("[VR] Backbuffer size inconsistency detected, resetting backbuffer size to {}x{}", window_width, window_height);
                            }

                            // m_backbuffer_inconsistency gets set to false on device reset.
                        }
                    }
                } else {
                    m_backbuffer_inconsistency = false;
                }
            }
        } else {
            m_backbuffer_inconsistency = false;

            window_width = (uint32_t)g_previous_size->w;
            window_height = (uint32_t)g_previous_size->h;
            g_previous_size = std::nullopt;
        }

        wanted_width = (float)window_width;
        wanted_height = (float)window_height;

        // Might be usable in other games too
        if (gi.is_sf6() || gi.tdb_ver() >= 69) {
            if (!is_gng) {
                sdk::via::window_borderless_w(window) = (float)window_width;
                sdk::via::window_borderless_h(window) = (float)window_height;
            }
        }
    }

    //auto out = original_func(scene_view, result);

    if (!m_in_render) {
        //return original_func(scene_view, result);
    }

    // spoof the size to the HMD's size
    if (gi.tdb_ver() < 73) {
        result[0] = wanted_width;
        result[1] = wanted_height;
    } else {
        // Stupid optimizations cause the game to not use the result variant of this function
        // but rather update the current scene view's size directly.
        sdk::via::sv_size_w(scene_view) = wanted_width;
        sdk::via::sv_size_h(scene_view) = wanted_height;
        //regenny_view->custom_display_size.w = wanted_width;
        //regenny_view->custom_display_size.h = wanted_height;
        //regenny_view->present_rect.w = wanted_width;
        //regenny_view->present_rect.h = wanted_height;
    }
}

void VR::on_camera_get_projection_matrix(REManagedObject* camera, Matrix4x4f* result) {
    if (result == nullptr || !g_framework->is_ready() || !is_hmd_active() || m_disable_projection_matrix_override) {
        return;
    }

    // SF6VR: only the main camera gets the headset's projection. SF6's menus draw 3D panels through other cameras into textures
    // (main menu: Cam_RenderTarget, FOV 20); with the headset's wide projection those panels came out tiny and the menu looked black.
    if (sf6lab::Lab::get().proj_primary_only.load() && camera != sdk::get_primary_camera()) {
        return;
    }

    // Get the projection matrix for the correct eye
    // For some reason we need to flip the projection matrix here?
    *result = get_current_projection_matrix(false);
}

Matrix4x4f* VR::gui_camera_get_projection_matrix_hook(REManagedObject* camera, Matrix4x4f* result) {
    auto original_func = g_projection_matrix_hook2->get_original<decltype(VR::gui_camera_get_projection_matrix_hook)>();

    auto& vr = VR::get();

    if (result == nullptr || !g_framework->is_ready() || !vr->is_hmd_active() || vr->m_disable_gui_camera_projection_matrix_override) {
        return original_func(camera, result);
    }

    /*if (camera != sdk::get_primary_camera()) {
        return original_func(camera, result);
    }*/

    if (!vr->m_in_render) {
       // return original_func(camera, result);
    }

    if (vr->m_in_lightshaft) {
        //return original_func(camera, result);
    }

    // Get the projection matrix for the correct eye
    // For some reason we need to flip the projection matrix here?
    if (sdk::GameIdentity::get().tdb_ver() > 49) {
        *result = vr->get_current_projection_matrix(false);
    } else {
        *result = vr->get_current_projection_matrix(true);
    }

    return result;
}

void VR::on_camera_get_view_matrix(REManagedObject* camera, Matrix4x4f* result) {
    if (result == nullptr || !g_framework->is_ready()) {
        return;
    }

    if (!is_hmd_active() || m_disable_view_matrix_override) {
        return;
    }

    if (camera != sdk::get_primary_camera()) {
        return;
    }

    auto& mtx = *result;

    //get the flipped eye to get the correct transform. something something right->left handedness i think
    const auto current_eye_transform = get_current_eye_transform(true);
    //auto current_head_pos = -(glm::inverse(vr->get_rotation(0)) * ((vr->get_position(0)) - vr->m_standing_origin));
    //current_head_pos.w = 0.0f;

    // Apply the complete eye transform. This fixes the need for parallel projections on all canted headsets like Pimax
    mtx = current_eye_transform * mtx;
}

void VR::inputsystem_update_hook(void* ctx, REManagedObject* input_system) {
    auto original_func = g_input_hook->get_original<decltype(VR::inputsystem_update_hook)>();

    if (!g_framework->is_ready()) {
        original_func(ctx, input_system);
        return;
    }

    auto& mod = VR::get();
    const auto now = std::chrono::steady_clock::now();
    auto is_using_controller = (now - mod->get_last_controller_update()) <= std::chrono::seconds(10);

    if (mod->get_controllers().empty()) {
        // no controllers connected, don't do anything
        original_func(ctx, input_system);
        return;
    }

    auto lstick = sdk::call_object_func<REManagedObject*>(input_system, "get_LStick", sdk::get_thread_context());
    auto rstick = sdk::call_object_func<REManagedObject*>(input_system, "get_RStick", sdk::get_thread_context());

    if (lstick == nullptr || rstick == nullptr) {
        original_func(ctx, input_system);
        return;
    }

    auto button_bits_obj = sdk::call_object_func<REManagedObject*>(input_system, "get_ButtonBits", sdk::get_thread_context(), input_system);

    if (button_bits_obj == nullptr) {
        original_func(ctx, input_system);
        return;
    }

    auto left_axis = mod->get_left_stick_axis();
    auto right_axis = mod->get_right_stick_axis();
    const auto left_axis_len = glm::length(left_axis);
    const auto right_axis_len = glm::length(right_axis);

    // Current actual button bits used by the game
    auto& button_bits_down = *sdk::get_object_field<uint64_t>(button_bits_obj, "Down");
    auto& button_bits_on = *sdk::get_object_field<uint64_t>(button_bits_obj, "On");
    auto& button_bits_up = *sdk::get_object_field<uint64_t>(button_bits_obj, "Up");

    //button_bits_down |= mod->m_button_states_down.to_ullong();
    //button_bits_on |= mod-> m_button_states_on.to_ullong();
    //button_bits_up |= mod->m_button_states_up.to_ullong();

    auto keep_button_down = [&](app::ropeway::InputDefine::Kind button) {
        if ((mod->m_button_states_on.to_ullong() & (uint64_t)button) == 0 && (mod->m_button_states_down.to_ullong() & (uint64_t)button) == 0) {
            return;
        }

        if ((mod->m_button_states_on.to_ullong() & (uint64_t)button) == 0) {
            if (mod->m_button_states_down.to_ullong() & (uint64_t)button) {
                button_bits_on |= (uint64_t)button;
                button_bits_down &= ~(uint64_t)button;
            } else {
                button_bits_down |= (uint64_t)button;
            }
        } else {
            button_bits_down &= ~(uint64_t)button;
            button_bits_on |= (uint64_t)button;
        }
    };

    const auto deadzone = mod->m_joystick_deadzone->value();

    if (left_axis_len > deadzone) {
        mod->m_last_controller_update = now;
        is_using_controller = true;

        // Override the left stick's axis values to the VR controller's values
        Vector3f axis{ left_axis.x, left_axis.y, 0.0f };
        sdk::call_object_func<void*>(lstick, "update", sdk::get_thread_context(), lstick, &axis, &axis);

        keep_button_down(app::ropeway::InputDefine::Kind::UI_L_STICK);
    }

    if (right_axis_len > deadzone) {
        mod->m_last_controller_update = now;
        is_using_controller = true;

        // Override the right stick's axis values to the VR controller's values
        Vector3f axis{ right_axis.x, right_axis.y, 0.0f };
        sdk::call_object_func<void*>(rstick, "update", sdk::get_thread_context(), rstick, &axis, &axis);

        keep_button_down(app::ropeway::InputDefine::Kind::UI_R_STICK);
    }

    // Causes the right stick to take effect properly
    if (is_using_controller) {
        sdk::call_object_func<void*>(input_system, "set_InputMode", sdk::get_thread_context(), input_system, app::ropeway::InputDefine::InputMode::Pad);
    }

    original_func(ctx, input_system);

    mod->openvr_input_to_re2_re3(input_system);
}

bool VR::on_pre_overlay_layer_draw(sdk::renderer::layer::Overlay* layer, void* render_ctx) {
    // just don't render anything at all.
    // overlays just seem to break stuff in VR.
    if (!is_hmd_active()) {
        return true;
    }

    // NOT RE3
    // for some reason RE3 has weird issues with the overlay rendering
    // causing double vision
    {
        const auto& gi = sdk::GameIdentity::get();
        if ((gi.tdb_ver() < 70 && !gi.is_re3()) || (gi.tdb_ver() >= 70 && !gi.is_re3() && !gi.is_re2() && !gi.is_re7() && !gi.is_re4() && !gi.is_sf6())) {
            if (m_allow_engine_overlays->value()) {
                return true;
            }
        }
    }

    return false;
}

bool VR::on_pre_overlay_layer_update(sdk::renderer::layer::Overlay* layer, void* render_ctx) {
    return true;
}

bool VR::on_pre_post_effect_layer_draw(sdk::renderer::layer::PostEffect* layer, void* render_ctx) {
    if (!is_hmd_active()) {
        return true;
    }

    auto scene_layer = layer->get_parent();
    const auto camera = sdk::get_primary_camera();

    if (camera == nullptr) {
        return true;
    }
    
    static auto render_output_type = sdk::find_type_definition("via.render.RenderOutput")->get_type();
    auto render_output_component = camera->find(render_output_type);

    if (render_output_component == nullptr) {
        return true;
    }

    if (!m_disable_post_effect_fix) {
        // Set the distortion type back to flatscreen mode
        // this will fix various graphical bugs
        //sdk::call_object_func_easy<void*>(render_output_component, "set_DistortionType", 0); // None

        if (scene_layer != nullptr) {
            m_previous_distortion_type = sdk::call_object_func_easy<uint32_t>(scene_layer, "get_DistortionType");
            m_set_next_post_effect_distortion_type = true;
            sdk::call_object_func_easy<void*>(scene_layer, "set_DistortionType", 0); // None
        }
    }

    return true;
}

void VR::on_post_effect_layer_draw(sdk::renderer::layer::PostEffect* layer, void* render_ctx) {
    if (!is_hmd_active()) {
        return;
    }

    if (!m_disable_post_effect_fix && m_set_next_post_effect_distortion_type) {
        auto scene_layer = layer->get_parent();

        // Restore the distortion type back to VR mode
        // to fix TAA
        if (scene_layer != nullptr) {
            sdk::call_object_func_easy<void*>(scene_layer, "set_DistortionType", m_previous_distortion_type); // Left
        }

        //mod->fix_temporal_effects();
        m_set_next_post_effect_distortion_type = false;
    }
}

bool VR::on_pre_post_effect_layer_update(sdk::renderer::layer::PostEffect* layer, void* render_ctx) {
    return true;
}

bool VR::on_pre_scene_layer_draw(sdk::renderer::layer::Scene* layer, void* render_ctx) {
    return true;
}

bool VR::on_pre_scene_layer_update(sdk::renderer::layer::Scene* layer, void* render_ctx) {
    if (!is_hmd_active()) {
        return true;
    }

    if (m_disable_temporal_fix) {
        return true;
    }

    auto scene_info = layer->get_scene_info();
    auto depth_distortion_scene_info = layer->get_depth_distortion_scene_info();
    auto filter_scene_info = layer->get_filter_scene_info();
    auto jitter_disable_scene_info = layer->get_jitter_disable_scene_info();
    auto z_prepass_scene_info = layer->get_z_prepass_scene_info();

    m_scene_layer_data = std::array<SceneLayerData, 5> {
        SceneLayerData{ scene_info },
        SceneLayerData{ depth_distortion_scene_info },
        SceneLayerData{ filter_scene_info },
        SceneLayerData{ jitter_disable_scene_info },
        SceneLayerData{ z_prepass_scene_info },
    };

    m_set_next_scene_layer_data = true;
    return true;
}

void VR::on_scene_layer_update(sdk::renderer::layer::Scene* layer, void* render_ctx) {
    if (!is_hmd_active()) {
        return;
    }

    // SF6VR lab "scenediff N" (leaf flicker): read only. For N left/right pairs, copy 0x800 bytes of the scene layer's SceneInfo
    // after the left eye's update and compare after the right eye's; log offsets that differ beyond the 7 matrices (0x1c0),
    // with both values as int and float. Looks for a frame index / jitter / noise seed that differs per eye.
    if (auto& lab = sf6lab::Lab::get(); lab.scene_diff.load() > 0) {
        static std::unordered_map<uintptr_t, std::array<uint8_t, 0x800>> s_left{};
        auto si = layer->get_scene_info();
        if (si != nullptr) {
            const bool left = (m_frame_count % 2) == m_left_eye_interval;
            auto key = (uintptr_t)si;
            if (left) {
                memcpy(s_left[key].data(), (void*)si, 0x800);
            } else if (auto it = s_left.find(key); it != s_left.end()) {
                std::string out{};
                int shown = 0;
                for (uint32_t o = 0x1c0; o < 0x800 && shown < 40; o += 4) {
                    const auto a = *(uint32_t*)(it->second.data() + o);
                    const auto b = *(uint32_t*)((uint8_t*)si + o);
                    if (a != b && *(float*)&a != -*(float*)&b) { // skip the mirrored eye-offset values of the matrices
                        out += fmt::format(" +{:x}:{}/{}({:.4g}/{:.4g})", o, a, b, *(float*)&a, *(float*)&b);
                        ++shown;
                    }
                }
                spdlog::info("[SF6LAB] SCENEDIFF layer {:x} frame {}:{}", key, m_frame_count, out);
                --lab.scene_diff;
            }
        }
    }

    if (m_disable_temporal_fix) {
        return;
    }

    if (m_set_next_scene_layer_data) {
        for (auto& d : m_scene_layer_data) {
            if (d.scene_info != nullptr) {
                d.scene_info->old_view_projection_matrix = d.view_projection_matrix;
            }
        }

        m_set_next_scene_layer_data = false;
    }
}

void VR::wwise_listener_update_hook(void* listener) {
    auto original_func = g_wwise_listener_update_hook->get_original<decltype(VR::wwise_listener_update_hook)>();

    if (!g_framework->is_ready()) {
        original_func(listener);
        return;
    }

    auto& mod = VR::get();

    if (!mod->is_hmd_active() || !mod->get_runtime()->loaded) {
        original_func(listener);
        return;
    }

    if (!mod->m_hmd_oriented_audio->value()) {
        original_func(listener);
        return;
    }

    std::scoped_lock _{mod->m_wwise_mtx};

    const auto& gi = sdk::GameIdentity::get();

    const auto skip_camera_set = (gi.is_re2() || gi.is_re3()) ? FirstPerson::get()->will_be_used() : false;

    if (!skip_camera_set) {
        mod->update_audio_camera();
    }

    const auto CAMERA_OFFSET = gi.tdb_ver() > 49 ? 0x50 : 0x58;

    auto& listener_camera = *(::REManagedObject**)((uintptr_t)listener + CAMERA_OFFSET);
    bool changed = false;

    if (listener_camera == nullptr) {
        auto primary_camera = sdk::get_primary_camera();

        if (primary_camera != nullptr) {
            listener_camera = primary_camera;
            changed = true;
        }
    }

    original_func(listener);

    if (changed) {
        listener_camera = nullptr;
    }

    if (!skip_camera_set) {
        mod->restore_audio_camera();
    }
}

// put it on the backburner
/*
float VR::get_sharpness_hook(void* tonemapping) {
    auto original_func = g_get_sharpness_hook->get_original<decltype(get_sharpness_hook)>();
    
    if (!g_framework->is_ready()) {
        return original_func(tonemapping);
    }

    auto& mod = VR::get();

    if (mod->m_disable_sharpening) {
        return 0.0f;
    }

    return original_func(tonemapping);
}
*/

// Called when the mod is initialized
std::optional<std::string> VR::on_initialize_d3d_thread() try {
    auto openvr_error = initialize_openvr();

    if (openvr_error || !m_openvr->loaded) {
        if (m_openvr->error) {
            spdlog::info("OpenVR failed to load: {}", *m_openvr->error);
        }

        m_openvr->is_hmd_active = false;
        m_openvr->was_hmd_active = false;
        m_openvr->needs_pose_update = false;

        // Attempt to load OpenXR instead
        auto openxr_error = initialize_openxr();

        if (openxr_error || !m_openxr->loaded) {
            m_openxr->needs_pose_update = false;
        }
    } else {
        m_openxr->error = 
R"(OpenVR loaded first.
If you want to use OpenXR, remove the openvr_api.dll from your game folder, 
and place the openxr_loader.dll in the same folder.)";
    }

    if (!get_runtime()->loaded) {
        // this is okay. we're not going to fail the whole thing entirely
        // so we're just going to return OK, but
        // when the VR mod draws its menu, it'll say "VR is not available"
        return Mod::on_initialize();
    }

    // Check whether the user has Hardware accelerated GPU scheduling enabled
    const auto hw_schedule_value = utility::get_registry_dword(
        HKEY_LOCAL_MACHINE,
        "SYSTEM\\CurrentControlSet\\Control\\GraphicsDrivers",
        "HwSchMode");

    if (hw_schedule_value) {
        m_has_hw_scheduling = *hw_schedule_value == 2;
    }

    auto hijack_error = hijack_resolution();

    if (hijack_error) {
        return hijack_error;
    }

    hijack_error = hijack_input();

    if (hijack_error) {
        return hijack_error;
    }

    hijack_error = hijack_camera();

    if (hijack_error) {
        return hijack_error;
    }

    hijack_error = hijack_wwise_listeners();

    if (hijack_error) {
        return hijack_error;
    }

    m_init_finished = true;

    // all OK
    return Mod::on_initialize();
} catch(...) {
    spdlog::error("Exception occurred in VR::on_initialize()");

    m_runtime->error = "Exception occurred in VR::on_initialize()";
    m_openxr->dll_missing = false;
    m_openvr->dll_missing = false;
    m_openxr->error = "Exception occurred in VR::on_initialize()";
    m_openvr->error = "Exception occurred in VR::on_initialize()";
    m_openvr->loaded = false;
    m_openvr->is_hmd_active = false;
    m_openxr->loaded = false;
    m_init_finished = false;

    return Mod::on_initialize();
}

void VR::on_lua_state_created(sol::state& lua) {
    lua.new_usertype<VR>("VR",
        "get_controllers", &VR::get_controllers,
        "get_position", &VR::get_position,
        "get_velocity", &VR::get_velocity,
        "get_angular_velocity", &VR::get_angular_velocity,
        "get_rotation", &VR::get_rotation,
        "get_transform", &VR::get_transform,
        "get_left_stick_axis", &VR::get_left_stick_axis,
        "get_right_stick_axis", &VR::get_right_stick_axis,
        "get_current_eye_transform", &VR::get_current_eye_transform,
        "get_current_projection_matrix", &VR::get_current_projection_matrix,
        "get_standing_origin", &VR::get_standing_origin,
        "set_standing_origin", &VR::set_standing_origin,
        "get_rotation_offset", &VR::get_rotation_offset,
        "set_rotation_offset", &VR::set_rotation_offset,
        "recenter_view", &VR::recenter_view,
        "get_gui_rotation_offset", &VR::get_gui_rotation_offset,
        "set_gui_rotation_offset", &VR::set_gui_rotation_offset,
        "recenter_gui", &VR::recenter_gui,
        "get_action_set", &VR::get_action_set,
        "get_active_action_set", &VR::get_active_action_set,
        "get_action_trigger", &VR::get_action_trigger,
        "get_action_grip", &VR::get_action_grip,
        "get_action_joystick", &VR::get_action_joystick,
        "get_action_joystick_click", &VR::get_action_joystick_click,
        "get_action_a_button", &VR::get_action_a_button,
        "get_action_b_button", &VR::get_action_b_button,
        "get_action_weapon_dial", &VR::get_action_weapon_dial,
        "get_action_minimap", &VR::get_action_minimap,
        "get_action_block", &VR::get_action_block,
        "get_action_dpad_up", &VR::get_action_dpad_up,
        "get_action_dpad_down", &VR::get_action_dpad_down,
        "get_action_dpad_left", &VR::get_action_dpad_left,
        "get_action_dpad_right", &VR::get_action_dpad_right,
        "get_action_heal", &VR::get_action_heal,
        "get_left_joystick", &VR::get_left_joystick,
        "get_right_joystick", &VR::get_right_joystick,
        "is_using_controllers", &VR::is_using_controllers,
        "is_openvr_loaded", &VR::is_openvr_loaded,
        "is_openxr_loaded", &VR::is_openxr_loaded,
        "is_hmd_active", &VR::is_hmd_active,
        "is_action_active", &VR::is_action_active,
        "is_using_hmd_oriented_audio", &VR::is_using_hmd_oriented_audio,
        "toggle_hmd_oriented_audio", &VR::toggle_hmd_oriented_audio,
        "apply_hmd_transform", [](VR* vr, glm::quat& rotation, Vector4f& position) {
            vr->apply_hmd_transform(rotation, position);
        },
        "trigger_haptic_vibration", &VR::trigger_haptic_vibration,
        "get_last_render_matrix", &VR::get_last_render_matrix,
        "should_handle_pause", [](VR* vr) { 
            return vr->get_runtime()->handle_pause;
        },
        "set_handle_pause", [](VR* vr, bool state) { 
            return vr->get_runtime()->handle_pause = state;
        },
        "unhide_crosshair", &VR::unhide_crosshair
    );

    lua["vrmod"] = this;
}

std::optional<std::string> VR::initialize_openvr() {
    m_openvr = std::make_shared<runtimes::OpenVR>();
    m_openvr->loaded = false;

    if (utility::load_module_from_current_directory(L"openvr_api.dll") == nullptr) {
        spdlog::info("[VR] Could not load openvr_api.dll");

        m_openvr->dll_missing = true;
        m_openvr->error = "Could not load openvr_api.dll";
        return Mod::on_initialize();
    }

    if (g_framework->is_dx12()) {
        m_d3d12.on_reset(this);
    } else {
        m_d3d11.on_reset(this);
    }

    m_openvr->needs_pose_update = true;
    m_openvr->got_first_poses = false;
    m_openvr->is_hmd_active = true;
    m_openvr->was_hmd_active = true;

    auto error = vr::VRInitError_None;
	m_openvr->hmd = vr::VR_Init(&error, vr::VRApplication_Scene);

    // check if error
    if (error != vr::VRInitError_None) {
        m_openvr->error = "VR_Init failed: " + std::string{vr::VR_GetVRInitErrorAsEnglishDescription(error)};
        return Mod::on_initialize();
    }

    if (m_openvr->hmd == nullptr) {
        m_openvr->error = "VR_Init failed: HMD is null";
        return Mod::on_initialize();
    }

    // get render target size
    m_openvr->update_render_target_size();

    if (vr::VRCompositor() == nullptr) {
        m_openvr->error = "VRCompositor failed to initialize.";
        return Mod::on_initialize();
    }

    auto input_error = initialize_openvr_input();

    if (input_error) {
        m_openvr->error = *input_error;
        return Mod::on_initialize();
    }

    auto overlay_error = m_overlay_component.on_initialize_openvr();

    if (overlay_error) {
        m_openvr->error = *overlay_error;
        return Mod::on_initialize();
    }
    
    m_openvr->loaded = true;
    m_openvr->error = std::nullopt;
    m_runtime = m_openvr;

    return Mod::on_initialize();
}

std::optional<std::string> VR::initialize_openvr_input() {
    const auto module_directory = REFramework::get_persistent_dir();

    // write default actions and bindings with the static strings we have
    for (auto& it : m_binding_files) {
        spdlog::info("Writing default binding file {}", it.first);

        std::ofstream file{ module_directory / it.first };
        file << it.second;
    }

    const auto actions_path = module_directory / "actions.json";
    auto input_error = vr::VRInput()->SetActionManifestPath(actions_path.string().c_str());

    if (input_error != vr::VRInputError_None) {
        return "VRInput failed to set action manifest path: " + std::to_string((uint32_t)input_error);
    }

    // get action set
    auto action_set_error = vr::VRInput()->GetActionSetHandle("/actions/default", &m_action_set);

    if (action_set_error != vr::VRInputError_None) {
        return "VRInput failed to get action set: " + std::to_string((uint32_t)action_set_error);
    }

    if (m_action_set == vr::k_ulInvalidActionSetHandle) {
        return "VRInput failed to get action set handle.";
    }

    for (auto& it : m_action_handles) {
        auto error = vr::VRInput()->GetActionHandle(it.first.c_str(), &it.second.get());

        if (error != vr::VRInputError_None) {
            return "VRInput failed to get action handle: (" + it.first + "): " + std::to_string((uint32_t)error);
        }

        if (it.second == vr::k_ulInvalidActionHandle) {
            return "VRInput failed to get action handle: (" + it.first + ")";
        }
    }

    m_active_action_set.ulActionSet = m_action_set;
    m_active_action_set.ulRestrictedToDevice = vr::k_ulInvalidInputValueHandle;
    m_active_action_set.nPriority = 0;

    detect_controllers();

    return std::nullopt;
}

std::optional<std::string> VR::initialize_openxr() {
    m_openxr = std::make_shared<runtimes::OpenXR>();

    spdlog::info("[VR] Initializing OpenXR");

    if (utility::load_module_from_current_directory(L"openxr_loader.dll") == nullptr) {
        spdlog::info("[VR] Could not load openxr_loader.dll");

        m_openxr->loaded = false;
        m_openxr->error = "Could not load openxr_loader.dll";

        return std::nullopt;
    }

    if (g_framework->is_dx12()) {
        m_d3d12.on_reset(this);
    } else {
        m_d3d11.on_reset(this);
    }

    m_openxr->needs_pose_update = true;
    m_openxr->got_first_poses = false;

    // Step 1: Create an instance
    spdlog::info("[VR] Creating OpenXR instance");

    XrResult result{XR_SUCCESS};

    // We may just be restarting OpenXR, so try to find an existing instance first
    if (m_openxr->instance == XR_NULL_HANDLE) {
        std::vector<const char*> extensions{};

        if (g_framework->is_dx12()) {
            extensions.push_back(XR_KHR_D3D12_ENABLE_EXTENSION_NAME);
        } else {
            extensions.push_back(XR_KHR_D3D11_ENABLE_EXTENSION_NAME);
        }

        XrInstanceCreateInfo instance_create_info{XR_TYPE_INSTANCE_CREATE_INFO};
        instance_create_info.next = nullptr;
        instance_create_info.enabledExtensionCount = (uint32_t)extensions.size();
        instance_create_info.enabledExtensionNames = extensions.data();

        strcpy(instance_create_info.applicationInfo.applicationName, g_framework->get_game_name());
        instance_create_info.applicationInfo.apiVersion = XR_CURRENT_API_VERSION;
        
        result = xrCreateInstance(&instance_create_info, &m_openxr->instance);

        // we can't convert the result to a string here
        // because the function requires the instance to be valid
        if (result != XR_SUCCESS) {
            m_openxr->error = "Could not create openxr instance: " + std::to_string((int32_t)result);
            spdlog::error("[VR] {}", m_openxr->error.value());

            return std::nullopt;
        }
    } else {
        spdlog::info("[VR] Found existing openxr instance");
    }
    
    // Step 2: Create a system
    spdlog::info("[VR] Creating OpenXR system");

    // We may just be restarting OpenXR, so try to find an existing system first
    if (m_openxr->system == XR_NULL_SYSTEM_ID) {
        XrSystemGetInfo system_info{XR_TYPE_SYSTEM_GET_INFO};
        system_info.formFactor = m_openxr->form_factor;

        result = xrGetSystem(m_openxr->instance, &system_info, &m_openxr->system);

        if (result != XR_SUCCESS) {
            m_openxr->error = "Could not create openxr system: " + m_openxr->get_result_string(result);
            spdlog::error("[VR] {}", m_openxr->error.value());

            return std::nullopt;
        }
    } else {
        spdlog::info("[VR] Found existing openxr system");
    }

    // Step 3: Create a session
    spdlog::info("[VR] Initializing graphics info");

    XrSessionCreateInfo session_create_info{XR_TYPE_SESSION_CREATE_INFO};

    if (g_framework->is_dx12()) {
        m_d3d12.openxr().initialize(session_create_info);
    } else {
        m_d3d11.openxr().initialize(session_create_info);
    }

    spdlog::info("[VR] Creating OpenXR session");
    session_create_info.systemId = m_openxr->system;
    result = xrCreateSession(m_openxr->instance, &session_create_info, &m_openxr->session);

    if (result != XR_SUCCESS) {
        m_openxr->error = "Could not create openxr session: " + m_openxr->get_result_string(result);
        spdlog::error("[VR] {}", m_openxr->error.value());

        return std::nullopt;
    }

    // Step 4: Create a space
    spdlog::info("[VR] Creating OpenXR space");

    // We may just be restarting OpenXR, so try to find an existing space first

    if (m_openxr->stage_space == XR_NULL_HANDLE) {
        XrReferenceSpaceCreateInfo space_create_info{XR_TYPE_REFERENCE_SPACE_CREATE_INFO};
        space_create_info.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_LOCAL;
        space_create_info.poseInReferenceSpace = {};
        space_create_info.poseInReferenceSpace.orientation.w = 1.0f;

        result = xrCreateReferenceSpace(m_openxr->session, &space_create_info, &m_openxr->stage_space);

        if (result != XR_SUCCESS) {
            m_openxr->error = "Could not create openxr stage space: " + m_openxr->get_result_string(result);
            spdlog::error("[VR] {}", m_openxr->error.value());

            return std::nullopt;
        }
    }

    if (m_openxr->view_space == XR_NULL_HANDLE) {
        XrReferenceSpaceCreateInfo space_create_info{XR_TYPE_REFERENCE_SPACE_CREATE_INFO};
        space_create_info.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_VIEW;
        space_create_info.poseInReferenceSpace = {};
        space_create_info.poseInReferenceSpace.orientation.w = 1.0f;

        result = xrCreateReferenceSpace(m_openxr->session, &space_create_info, &m_openxr->view_space);

        if (result != XR_SUCCESS) {
            m_openxr->error = "Could not create openxr view space: " + m_openxr->get_result_string(result);
            spdlog::error("[VR] {}", m_openxr->error.value());

            return std::nullopt;
        }
    }

    // Step 5: Get the system properties
    spdlog::info("[VR] Getting OpenXR system properties");

    XrSystemProperties system_properties{XR_TYPE_SYSTEM_PROPERTIES};
    result = xrGetSystemProperties(m_openxr->instance, m_openxr->system, &system_properties);

    if (result != XR_SUCCESS) {
        m_openxr->error = "Could not get system properties: " + m_openxr->get_result_string(result);
        spdlog::error("[VR] {}", m_openxr->error.value());

        return std::nullopt;
    }

    spdlog::info("[VR] OpenXR system Name: {}", system_properties.systemName);
    {
        // SF6VR: flat panels on the right layer for the runtime (standards TECHNIQUES.md "Flat panels: quad or projection layer",
        // Auto only in Phase 1): Virtual Desktop gets the menu drawn into the eye images, everything else a quad layer
        XrInstanceProperties ip{XR_TYPE_INSTANCE_PROPERTIES};
        xrGetInstanceProperties(m_openxr->instance, &ip);
        std::string rn{ip.runtimeName};
        const bool vd = rn.find("VirtualDesktop") != std::string::npos || rn.find("Virtual Desktop") != std::string::npos ||
            getenv("SF6VR_LAB_STEADY") != nullptr;
        sf6vr::Menu::get().picture_auto_steady = vd;
        sf6vr::Menu::get().apply_picture(); // build 17: the Picture row can override Auto (Steady / Panel)
        spdlog::info("[SF6VR] PICTURE Auto: runtime \"{}\" {}.{}.{}, headset \"{}\": menu on the {}", rn, XR_VERSION_MAJOR(ip.runtimeVersion),
            XR_VERSION_MINOR(ip.runtimeVersion), XR_VERSION_PATCH(ip.runtimeVersion), system_properties.systemName,
            vd ? "eye images (projection, Steady)" : "quad layer (Panel)");
    }
    spdlog::info("[VR] OpenXR system Vendor: {}", system_properties.vendorId);
    spdlog::info("[VR] OpenXR system max width: {}", system_properties.graphicsProperties.maxSwapchainImageWidth);
    spdlog::info("[VR] OpenXR system max height: {}", system_properties.graphicsProperties.maxSwapchainImageHeight);
    spdlog::info("[VR] OpenXR system supports {} layers", system_properties.graphicsProperties.maxLayerCount);
    spdlog::info("[VR] OpenXR system orientation: {}", system_properties.trackingProperties.orientationTracking);
    spdlog::info("[VR] OpenXR system position: {}", system_properties.trackingProperties.positionTracking);

    // Step 6: Get the view configuration properties
    m_openxr->update_render_target_size();

    // Step 7: Create a view
    if (!m_openxr->view_configs.empty()){
        m_openxr->views.resize(m_openxr->view_configs.size(), {XR_TYPE_VIEW});
        m_openxr->stage_views.resize(m_openxr->view_configs.size(), {XR_TYPE_VIEW});
    }

    if (m_openxr->view_configs.empty()) {
        m_openxr->error = "No view configurations found";
        spdlog::error("[VR] {}", m_openxr->error.value());

        return std::nullopt;
    }

    m_openxr->loaded = true;
    m_runtime = m_openxr;

    if (auto err = initialize_openxr_input()) {
        m_openxr->error = err.value();
        m_openxr->loaded = false;
        spdlog::error("[VR] {}", m_openxr->error.value());

        return std::nullopt;
    }

    detect_controllers();

    if (m_init_finished) {
        // This is usually done in on_config_load
        // but the runtime can be reinitialized, so we do it here instead
        initialize_openxr_swapchains();
    }

    return std::nullopt;
}

std::optional<std::string> VR::initialize_openxr_input() {
    if (auto err = m_openxr->initialize_actions(VR::actions_json)) {
        m_openxr->error = err.value();
        spdlog::error("[VR] {}", m_openxr->error.value());

        return std::nullopt;
    }
    
    for (auto& it : m_action_handles) {
        auto openxr_action_name = m_openxr->translate_openvr_action_name(it.first);

        if (m_openxr->action_set.action_map.contains(openxr_action_name)) {
            it.second.get() = (decltype(it.second)::type)m_openxr->action_set.action_map[openxr_action_name];
            spdlog::info("[VR] Successfully mapped action {} to {}", it.first, openxr_action_name);
        }
    }

    m_left_joystick = (decltype(m_left_joystick))VRRuntime::Hand::LEFT;
    m_right_joystick = (decltype(m_right_joystick))VRRuntime::Hand::RIGHT;

    return std::nullopt;
}

std::optional<std::string> VR::initialize_openxr_swapchains() {
    // This depends on the config being loaded.
    if (!m_init_finished) {
        return std::nullopt;
    }

    spdlog::info("[VR] Creating OpenXR swapchain");

    if (g_framework->is_dx12()) {
        auto err = m_d3d12.openxr().create_swapchains();

        if (err) {
            m_openxr->error = err.value();
            m_openxr->loaded = false;
            spdlog::error("[VR] {}", m_openxr->error.value());

            return m_openxr->error;
        }
    } else {
        auto err = m_d3d11.openxr().create_swapchains();

        if (err) {
            m_openxr->error = err.value();
            m_openxr->loaded = false;
            spdlog::error("[VR] {}", m_openxr->error.value());
            return m_openxr->error;
        }
    }

    return std::nullopt;
}

std::optional<std::string> VR::hijack_resolution() {
    // moved to global hook class
    return std::nullopt;
}

std::optional<std::string> VR::hijack_input() {
    if (sdk::GameIdentity::get().is_re2() || sdk::GameIdentity::get().is_re3()) {
        spdlog::info("[VR] Hijacking InputSystem");

        // We're going to hook InputSystem.update so we can
        // override the analog stick values with the VR controller's
        auto func = sdk::find_native_method(game_namespace("InputSystem"), "update");

        if (func == nullptr) {
            return "VR init failed: InputSystem.update function not found.";
        }

        spdlog::info("InputSystem.update: {:x}", (uintptr_t)func);

        // Hook the native function
        g_input_hook = std::make_unique<FunctionHook>(func, inputsystem_update_hook);

        if (!g_input_hook->create()) {
            return "VR init failed: InputSystem.update native function hook failed.";
        }
    }

    return std::nullopt;
}

std::optional<std::string> VR::hijack_camera() {
    spdlog::info("[VR] Hijacking Camera");

    const auto get_projection_matrix = (uintptr_t)sdk::find_native_method("via.Camera", "get_ProjectionMatrix");

    ///////////////////////////////
    // Hook GUI camera projection matrix start
    ///////////////////////////////
    auto func = sdk::find_native_method("via.gui.GUICamera", "get_ProjectionMatrix");

    if (func != nullptr) {
        spdlog::info("via.gui.GUICamera.get_ProjectionMatrix: {:x}", (uintptr_t)func);
        
        // Pattern scan for the native function call
        auto ref = utility::scan((uintptr_t)func, 0x100, "49 8B C8 E8");

        if (ref) {
            auto native_func = utility::calculate_absolute(*ref + 4);

            if (native_func != get_projection_matrix) {
                // Hook the native function
                g_projection_matrix_hook2 = std::make_unique<FunctionHook>(native_func, gui_camera_get_projection_matrix_hook);

                if (g_projection_matrix_hook2->create()) {
                    spdlog::info("Hooked via.gui.GUICamera.get_ProjectionMatrix");
                }
            } else {
                spdlog::info("Did not hook via.gui.GUICamera.get_ProjectionMatrix, same as via.Camera.get_ProjectionMatrix");
            }
        }
    }

    return std::nullopt;
}

std::optional<std::string> VR::hijack_wwise_listeners() {
    const auto& gi = sdk::GameIdentity::get();
    if (!gi.is_re4() && !gi.is_sf6() && gi.tdb_ver() < 73) {
        spdlog::info("[VR] Hijacking WwiseListener");

        const auto t = sdk::find_type_definition("via.wwise.WwiseListener");

        if (t == nullptr) {
            return "VR init failed: via.wwise.WwiseListener type not found.";
        }

        const auto update_method = t->get_method("update");

        if (update_method == nullptr) {
            return "VR init failed: via.wwise.WwiseListener.update method not found.";
        }

        const auto func_wrapper = update_method->get_function();

        if (func_wrapper == nullptr) {
            return "VR init failed: via.wwise.WwiseListener.update native function not found.";
        }
    
        spdlog::info("via.wwise.WwiseListener.update: {:x}", (uintptr_t)func_wrapper);
    
        // Use hde to disassemble the method and find the first jmp, which jmps to the real function
        // in the vtable
        const auto jmp = utility::scan_disasm((uintptr_t)func_wrapper, 10, "48 FF");

        if (!jmp) {
            return "VR init failed: could not find jmp opcode in via.wwise.WwiseListener.update native function.";
        }

        const auto vtable_index = *(uint8_t*)(*jmp + 3) / sizeof(void*);
        spdlog::info("via.wwise.WwiseListener.update vtable index: {}", vtable_index);
        spdlog::info("Attempting to create fake via.wwise.WwiseListener instance");

        const void* fake_obj = t->create_instance_full();

        if (fake_obj == nullptr) {
            return "VR init failed: Failed to create fake via.wwise.WwiseListener instance.";
        }
    
        spdlog::info("Attempting to read vtable from fake via.wwise.WwiseListener instance");
        auto obj_vtable = *(void***)fake_obj;

        if (obj_vtable == nullptr) {
            return "VR init failed: via.wwise.WwiseListener vtable not found.";
        }

        spdlog::info("via.wwise.WwiseListener vtable: {:x}", (uintptr_t)obj_vtable - g_framework->get_module());

        auto update_native = obj_vtable[vtable_index];

        if (update_native == 0) {
            return "VR init failed: via.wwise.WwiseListener update native not found.";
        }

        spdlog::info("via.wwise.WwiseListener.update: {:x}", (uintptr_t)update_native);

        g_wwise_listener_update_hook = std::make_unique<FunctionHook>(update_native, wwise_listener_update_hook);

        if (!g_wwise_listener_update_hook->create()) {
            return "VR init failed: via.wwise.WwiseListener update native function hook failed.";
        }
    }

    return std::nullopt;
}

bool VR::detect_controllers() {
    // already detected
    if (!m_controllers.empty()) {
        return true;
    }

    if (get_runtime()->is_openvr()) {
        auto left_joystick_origin_error = vr::EVRInputError::VRInputError_None;
        auto right_joystick_origin_error = vr::EVRInputError::VRInputError_None;

        vr::InputOriginInfo_t left_joystick_origin_info{};
        vr::InputOriginInfo_t right_joystick_origin_info{};

        // Get input origin info for the joysticks
        // get the source input device handles for the joysticks
        auto left_joystick_error = vr::VRInput()->GetInputSourceHandle("/user/hand/left", &m_left_joystick);

        if (left_joystick_error != vr::VRInputError_None) {
            return false;
        }

        auto right_joystick_error = vr::VRInput()->GetInputSourceHandle("/user/hand/right", &m_right_joystick);

        if (right_joystick_error != vr::VRInputError_None) {
            return false;
        }

        left_joystick_origin_info = {};
        right_joystick_origin_info = {};

        left_joystick_origin_error = vr::VRInput()->GetOriginTrackedDeviceInfo(m_left_joystick, &left_joystick_origin_info, sizeof(left_joystick_origin_info));
        right_joystick_origin_error = vr::VRInput()->GetOriginTrackedDeviceInfo(m_right_joystick, &right_joystick_origin_info, sizeof(right_joystick_origin_info));
        if (left_joystick_origin_error != vr::EVRInputError::VRInputError_None || right_joystick_origin_error != vr::EVRInputError::VRInputError_None) {
            return false;
        }

        // Instead of manually going through the devices,
        // We do this. The order of the devices isn't always guaranteed to be
        // Left, and then right. Using the input state handles will always
        // Get us the correct device indices.
        m_controllers.push_back(left_joystick_origin_info.trackedDeviceIndex);
        m_controllers.push_back(right_joystick_origin_info.trackedDeviceIndex);
        m_controllers_set.insert(left_joystick_origin_info.trackedDeviceIndex);
        m_controllers_set.insert(right_joystick_origin_info.trackedDeviceIndex);

        spdlog::info("Left Hand: {}", left_joystick_origin_info.trackedDeviceIndex);
        spdlog::info("Right Hand: {}", right_joystick_origin_info.trackedDeviceIndex);
    } else if (get_runtime()->is_openxr()) {
        // ezpz
        m_controllers.push_back(1);
        m_controllers.push_back(2);
        m_controllers_set.insert(1);
        m_controllers_set.insert(2);

        spdlog::info("Left Hand: {}", 1);
        spdlog::info("Right Hand: {}", 2);
    }


    return true;
}

bool VR::is_any_action_down() {
    if (!m_runtime->ready() || !is_using_controllers()) {
        return false;
    }

    const auto left_axis = get_left_stick_axis();
    const auto right_axis = get_right_stick_axis();

    if (glm::length(left_axis) >= m_joystick_deadzone->value()) {
        return true;
    }

    if (glm::length(right_axis) >= m_joystick_deadzone->value()) {
        return true;
    }

    for (auto& it : m_action_handles) {
        if (is_action_active(it.second, m_left_joystick) || is_action_active(it.second, m_right_joystick)) {
            return true;
        }
    }

    return false;
}

void VR::update_hmd_state() {
    auto runtime = get_runtime();
    
    if (runtime->get_synchronize_stage() == VRRuntime::SynchronizeStage::EARLY) {
        if (runtime->is_openxr()) {
            if (g_framework->get_renderer_type() == REFramework::RendererType::D3D11) {
                if (!runtime->got_first_sync || runtime->synchronize_frame() != VRRuntime::Error::SUCCESS) {
                    return;
                }  
            } else if (runtime->synchronize_frame() != VRRuntime::Error::SUCCESS) {
                return;
            }

            m_openxr->begin_frame();
        } else {
            if (runtime->synchronize_frame() != VRRuntime::Error::SUCCESS) {
                return;
            }
        }
    }
    
    runtime->update_poses();

    // Update the poses used for the game
    // If we used the data directly from the WaitGetPoses call, we would have to lock a different mutex and wait a long time
    // This is because the WaitGetPoses call is blocking, and we don't want to block any game logic
    if (runtime->wants_reset_origin && runtime->ready() && runtime->got_first_valid_poses) {
        std::unique_lock _{ runtime->pose_mtx };
        set_rotation_offset(glm::identity<glm::quat>());
        m_standing_origin = get_position_unsafe(vr::k_unTrackedDeviceIndex_Hmd);

        runtime->wants_reset_origin = false;
    }

    runtime->update_matrices(m_nearz, m_farz);

    runtime->got_first_poses = true;

    // Forcefully update the camera transform after submitting the frame
    // because the game logic thread does not run in sync with the rendering thread
    // This will massively improve HMD rotation smoothness for the user
    // if this is not done, the left eye will jitter a lot
    if (sdk::GameIdentity::get().is_re2() || sdk::GameIdentity::get().is_re3()) {
        auto camera = sdk::get_primary_camera();

        if (camera != nullptr && camera->get_game_object() != nullptr && camera->get_game_object()->get_transform() != nullptr) {
            FirstPerson::get()->on_update_transform(camera->get_game_object()->get_transform());
        }
    }
}

void VR::update_action_states() {
    auto runtime = get_runtime();

    if (runtime->wants_reinitialize) {
        return;
    }

    if (runtime->is_openvr()) {
        const auto start_time = std::chrono::high_resolution_clock::now();

        auto error = vr::VRInput()->UpdateActionState(&m_active_action_set, sizeof(m_active_action_set), 1);

        if (error != vr::VRInputError_None) {
            spdlog::error("VRInput failed to update action state: {}", (uint32_t)error);
        }

        const auto end_time = std::chrono::high_resolution_clock::now();
        const auto time_delta = end_time - start_time;

        m_last_input_delay = time_delta;
        m_avg_input_delay = (m_avg_input_delay + time_delta) / 2;

        if ((end_time - start_time) >= std::chrono::milliseconds(30)) {
            spdlog::warn("VRInput update action state took too long: {}ms", std::chrono::duration_cast<std::chrono::milliseconds>(end_time - start_time).count());

            //reinitialize_openvr();
            runtime->wants_reinitialize = true;
        }   
    } else {
        get_runtime()->update_input();
    }

    if (m_recenter_view_key->is_key_down_once()) {
        recenter_view();
    }

    if (m_set_standing_key->is_key_down_once()) {
        set_standing_origin(get_position(0));
    }
}

void VR::update_camera() {
    if (!is_hmd_active()) {
        m_needs_camera_restore = false;
        return;
    }

    if (inside_on_end) {
        return;
    }

    auto camera = sdk::get_primary_camera();

    if (camera == nullptr) {
        spdlog::error("VR: Failed to get primary camera!");
        return;
    }

    static auto via_camera = sdk::find_type_definition("via.Camera");
    static auto get_near_clip_plane_method = via_camera->get_method("get_NearClipPlane");
    static auto get_far_clip_plane_method = via_camera->get_method("get_FarClipPlane");
    static auto set_far_clip_plane_method = via_camera->get_method("set_FarClipPlane");
    static auto set_fov_method = via_camera->get_method("set_FOV");
    static auto set_vertical_enable_method = via_camera->get_method("set_VerticalEnable");
    static auto set_aspect_ratio_method = via_camera->get_method("set_AspectRatio");

    if (m_use_custom_view_distance->value()) {
        set_far_clip_plane_method->call<void*>(sdk::get_thread_context(), camera, m_view_distance->value());
    }

    m_nearz = get_near_clip_plane_method->call<float>(sdk::get_thread_context(), camera);
    m_farz = get_far_clip_plane_method->call<float>(sdk::get_thread_context(), camera);

    // Disable certain effects like the 3D overlay during the sewer gators
    // section in RE7
    disable_bad_effects();
    // Disable lens distortion
    set_lens_distortion(false);

    if ((sdk::GameIdentity::get().is_re2() || sdk::GameIdentity::get().is_re3()) && FirstPerson::get()->will_be_used()) {
        m_needs_camera_restore = false;

        auto camera_object = camera->get_game_object();

        if (camera_object == nullptr || camera_object->get_transform() == nullptr) {
            return;
        }

        auto camera_joint = utility::re_transform::get_joint(*camera_object->get_transform(), 0);

        if (camera_joint == nullptr) {
            return;
        }

        m_original_camera_position = sdk::get_joint_position(camera_joint);
        m_original_camera_rotation = sdk::get_joint_rotation(camera_joint);
        m_original_camera_matrix = Matrix4x4f{m_original_camera_rotation};
        m_original_camera_matrix[3] = m_original_camera_position;

        return;
    }

    update_camera_origin();

    auto projection_matrix = get_current_projection_matrix(true);

    // Steps towards getting lens flares and volumetric lighting working
    // Get the FOV from the projection matrix
    const auto vfov = glm::degrees(2.0f * std::atan(1.0f / projection_matrix[1][1]));
    const auto aspect = projection_matrix[1][1] / projection_matrix[0][0];
    const auto hfov = vfov * aspect;
    
    //spdlog::info("vFOV: {}", vfov);
    //spdlog::info("Aspect: {}", aspect);

    set_fov_method->call<void*>(sdk::get_thread_context(), camera, vfov);
    set_vertical_enable_method->call<void*>(sdk::get_thread_context(), camera, true);
    set_aspect_ratio_method->call<void*>(sdk::get_thread_context(), camera, aspect);

    m_needs_camera_restore = true;
}

void VR::update_camera_origin() {
    if (!is_hmd_active()) {
        return;
    }

    // this means that the user just put the headset on or something
    // and we caught them in a bad frame
    if (inside_on_end && !m_needs_camera_restore) {
        return;
    }

    auto camera = sdk::get_primary_camera();

    if (camera == nullptr) {
        m_needs_camera_restore = false;
        return;
    }

    auto camera_object = camera->get_game_object();

    if (camera_object == nullptr || camera_object->get_transform() == nullptr) {
        spdlog::error("VR: Failed to get camera game object or transform!");
        m_needs_camera_restore = false;
        return;
    }

    auto camera_joint = utility::re_transform::get_joint(*camera_object->get_transform(), 0);

    if (camera_joint == nullptr) {
        spdlog::error("VR: Failed to get camera joint!");
        m_needs_camera_restore = false;
        return;
    }

    if (!inside_on_end) {
        m_original_camera_position = sdk::get_joint_position(camera_joint);
        m_original_camera_rotation = sdk::get_joint_rotation(camera_joint);
        m_original_camera_matrix = Matrix4x4f{m_original_camera_rotation};
        m_original_camera_matrix[3] = m_original_camera_position;
        sf6_steady_update(m_original_camera_position, m_original_camera_rotation); // SF6VR build 14
    }

    apply_hmd_transform(camera_joint);
}

void VR::apply_hmd_transform(glm::quat& rotation, Vector4f& position) {
    const auto rotation_offset = get_rotation_offset();
    const auto current_hmd_rotation = glm::normalize(rotation_offset * glm::quat{get_rotation(0)});
    
    glm::quat new_rotation{};
    glm::quat camera_rotation{};
    
    if (!m_decoupled_pitch->value()) {
        camera_rotation = rotation;
        new_rotation = glm::normalize(rotation * current_hmd_rotation);
    } else if (m_decoupled_pitch->value()) {
        // facing forward matrix
        const auto camera_rotation_matrix = utility::math::remove_y_component(Matrix4x4f{rotation});
        camera_rotation = glm::quat{camera_rotation_matrix};
        new_rotation = glm::normalize(camera_rotation * current_hmd_rotation);
    }

    auto current_relative_pos = rotation_offset * (get_position(0) - m_standing_origin) /*+ current_relative_eye_pos*/;
    current_relative_pos.w = 0.0f;
    current_relative_pos *= sf6_world_scale_factor(); // SF6VR build 12: Fighter size

    auto current_head_pos = camera_rotation * current_relative_pos;

    rotation = new_rotation;
    position = position + current_head_pos;
}

void VR::apply_hmd_transform(::REJoint* camera_joint) {
    auto rotation = m_original_camera_rotation;
    auto position = m_original_camera_position;
    if (sf6_steady_on() && g_sf6_steady_init) { // SF6VR build 14: Fight camera = Steady
        rotation = g_sf6_steady_rot;
        position = g_sf6_steady_pos;
    }

    apply_hmd_transform(rotation, position);

    sdk::set_joint_rotation(camera_joint, rotation);

    if (m_positional_tracking) {
        sdk::set_joint_position(camera_joint, position);   
    }
}

bool VR::is_hand_behind_head(VRRuntime::Hand hand, float sensitivity) const {
    if (hand > VRRuntime::Hand::RIGHT || !is_using_controllers()) {
        return false;
    }

    const auto hand_index = get_controllers()[(uint32_t)hand];

    const auto hmd = get_transform(0);
    const auto hand_pos = get_position(hand_index);
    const auto hmd_delta = Vector3f{hand_pos - hmd[3]};
    const auto distance = glm::length(hmd_delta);

    if (distance >= 0.3f) {
        return false;
    }

    const auto hmd_dir = glm::normalize(hmd_delta);

    const auto& hmd_forward = hmd[2];
    const auto flattened_forward = glm::normalize(Vector3f{hmd_forward.x, 0.0f, hmd_forward.z});

    const auto hand_dot_flat_raw = glm::dot(flattened_forward, hmd_dir);
    return hand_dot_flat_raw >= sensitivity;
}

void VR::update_audio_camera() {
    if (!is_hmd_active()) {
        return;
    }

    auto camera = sdk::get_primary_camera();

    if (camera == nullptr) {
        return;
    }

    auto camera_object = camera->get_game_object();

    if (camera_object == nullptr || camera_object->get_transform() == nullptr) {
        return;
    }

    auto camera_joint = utility::re_transform::get_joint(*camera_object->get_transform(), 0);

    if (camera_joint == nullptr) {
        return;
    }

    m_original_audio_camera_position = sdk::get_joint_position(camera_joint);
    m_original_audio_camera_rotation = sdk::get_joint_rotation(camera_joint);
    m_needs_audio_restore = true;

    auto rotation = m_original_audio_camera_rotation;
    auto position = m_original_audio_camera_position;

    apply_hmd_transform(rotation, position);

    sdk::set_joint_rotation(camera_joint, rotation);

    if (m_positional_tracking) {
        sdk::set_joint_position(camera_joint, position);   
    }
}

void VR::update_render_matrix() {
    auto camera = sdk::get_primary_camera();

    if (camera == nullptr) {
        return;
    }

    auto camera_object = camera->get_game_object();

    if (camera_object == nullptr || camera_object->get_transform() == nullptr) {
        return;
    }

    auto camera_joint = utility::re_transform::get_joint(*camera_object->get_transform(), 0);

    if (camera_joint == nullptr) {
        return;
    }

    m_render_camera_matrix = Matrix4x4f{sdk::get_joint_rotation(camera_joint)};
    m_render_camera_matrix[3] = sdk::get_joint_position(camera_joint);
}

void VR::restore_audio_camera() {
    if (!m_needs_audio_restore) {
        return;
    }

    if ((sdk::GameIdentity::get().is_re2() || sdk::GameIdentity::get().is_re3()) && FirstPerson::get()->will_be_used()) {
        m_needs_audio_restore = false;
        return;
    }

    auto camera = sdk::get_primary_camera();

    if (camera == nullptr) {
        m_needs_audio_restore = false;
        return;
    }

    auto camera_object = camera->get_game_object();

    if (camera_object == nullptr || camera_object->get_transform() == nullptr) {
        m_needs_audio_restore = false;
        return;
    }

    //camera_object->get_transform()->worldTransform = m_original_camera_matrix;

    auto joint = utility::re_transform::get_joint(*camera_object->get_transform(), 0);

    if (joint == nullptr) {
        m_needs_audio_restore = false;
        return;
    }

    sdk::set_joint_rotation(joint, m_original_audio_camera_rotation);
    sdk::set_joint_position(joint, m_original_audio_camera_position);

    m_needs_audio_restore = false;
}

void VR::restore_camera() {
    if (!m_needs_camera_restore) {
        return;
    }

    if ((sdk::GameIdentity::get().is_re2() || sdk::GameIdentity::get().is_re3()) && FirstPerson::get()->will_be_used()) {
        m_needs_camera_restore = false;
        return;
    }

    auto camera = sdk::get_primary_camera();

    if (camera == nullptr) {
        m_needs_camera_restore = false;
        return;
    }

    auto camera_object = camera->get_game_object();

    if (camera_object == nullptr || camera_object->get_transform() == nullptr) {
        m_needs_camera_restore = false;
        return;
    }

    //camera_object->get_transform()->worldTransform = m_original_camera_matrix;

    auto joint = utility::re_transform::get_joint(*camera_object->get_transform(), 0);

    if (joint == nullptr) {
        m_needs_camera_restore = false;
        return;
    }

    sdk::set_joint_rotation(joint, m_original_camera_rotation);
    sdk::set_joint_position(joint, m_original_camera_position);
    m_needs_camera_restore = false;
}

void VR::set_lens_distortion(bool value) {
    if (!m_force_lensdistortion_settings->value()) {
        return;
    }

    if (sdk::GameIdentity::get().is_re7()) {
        auto camera = sdk::get_primary_camera();

        if (camera == nullptr) {
            return;
        }

        static auto lens_distortion_tdef = sdk::find_type_definition(game_namespace("LensDistortionController"));
        static auto lens_distortion_t = lens_distortion_tdef->get_type();

        auto lens_distortion_component = camera->find(lens_distortion_t);

        if (lens_distortion_component != nullptr) {
            // Get "LensDistortion" field
            auto lens_distortion = *sdk::get_object_field<REManagedObject*>(lens_distortion_component, "LensDistortion");

            if (lens_distortion != nullptr) {
                // Call "set_Enabled" method
                sdk::call_object_func<void*>(lens_distortion, "set_Enabled", sdk::get_thread_context(), lens_distortion, value);
            }
        }
    }
}

void VR::disable_bad_effects() {
    auto context = sdk::get_thread_context();

    auto application = sdk::Application::get();

    // minor optimizations to prevent hashing and map lookups every frame
    static auto renderer_t = sdk::find_type_definition("via.render.Renderer");

    static auto get_render_config_method = renderer_t->get_method("get_RenderConfig");

    static auto render_config_t = sdk::find_type_definition("via.render.RenderConfig");

    static auto get_framerate_setting_method = render_config_t->get_method("get_FramerateSetting");
    static auto set_framerate_setting_method = render_config_t->get_method("set_FramerateSetting");

    static auto get_antialiasing_method = render_config_t->get_method("get_AntiAliasing");
    static auto set_antialiasing_method = render_config_t->get_method("set_AntiAliasing");

    static auto get_lens_distortion_setting_method = render_config_t->get_method("getLensDistortionSetting");
    static auto set_lens_distortion_setting_method = render_config_t->get_method("setLensDistortionSetting");

    static auto get_motion_blur_enable_method = render_config_t->get_method("get_MotionBlurEnable");
    static auto set_motion_blur_enable_method = render_config_t->get_method("set_MotionBlurEnable");

    static auto get_vsync_method = render_config_t->get_method("get_VSync");
    static auto set_vsync_method = render_config_t->get_method("set_VSync");

    static auto get_transparent_buffer_quality_method = render_config_t->get_method("get_TransparentBufferQuality");
    static auto set_transparent_buffer_quality_method = render_config_t->get_method("set_TransparentBufferQuality");

    static auto get_lensflare_enable_method = render_config_t->get_method("get_LensFlareEnable");
    static auto set_lensflare_enable_method = render_config_t->get_method("set_LensFlareEnable");

    static auto get_colorspace_method = render_config_t->get_method("get_ColorSpace");
    static auto set_colorspace_method = render_config_t->get_method("set_ColorSpace");

    static auto get_dynamic_shadow_enable_method = render_config_t->get_method("get_DynamicShadowEnable");
    static auto set_dynamic_shadow_enable_method = render_config_t->get_method("set_DynamicShadowEnable");

    static auto get_hdrmode_method = renderer_t->get_method("get_HDRMode");
    static auto set_hdrmode_method = renderer_t->get_method("set_HDRMode");

    static auto get_hdr_display_mode_enable_method = renderer_t->get_method("get_HDRDisplayModeEnable");
    static auto set_hdr_display_mode_enable_method = renderer_t->get_method("set_HDRDisplayModeEnable");

    static auto get_delay_render_enable_method = renderer_t->get_method("get_DelayRenderEnable");
    static auto set_delay_render_enable_method = renderer_t->get_method("set_DelayRenderEnable");

    auto renderer = renderer_t->get_instance();

    auto render_config = get_render_config_method->call<::REManagedObject*>(context, renderer);

    if (render_config == nullptr) {
        spdlog::info("No render config!");
        return;
    }

    // SF6VR: the VR-unfriendly effects off once per launch when VR starts (standards "VR-unfriendly effects off"); players may
    // turn them back on in the game's options afterwards. Ambient occlusion, SSR, bloom, chromatic aberration, film grain,
    // depth of field (motion blur, lens flare, lens distortion are praydog's, every frame). One GAMESET line with the result.
    if (sdk::GameIdentity::get().is_sf6()) {
        static bool s_done = false;
        // Build 18: the menu's "Load VR baseline" (1) and "Load best VR performance" (2) buttons run the same writes on the game
        // thread; 2 also lowers shadows and turns contact shadows off (RigB: about 2 % more pairs a second, CPU bound there).
        const int preset = sf6vr::Menu::get().preset_request.exchange(0);
        if (!s_done || preset != 0) {
            s_done = true;
            std::string log{};
            auto get_i = [&](const char* name) -> int {
                auto m = render_config_t->get_method(name);
                return m != nullptr ? (int)m->call<uint32_t>(context, render_config) : -1;
            };
            auto set_i = [&](const char* getter, const char* setter, int value, const char* label) {
                auto g = render_config_t->get_method(getter);
                auto st = render_config_t->get_method(setter);
                if (g == nullptr || st == nullptr) {
                    log += fmt::format(" {} not found;", label);
                    return;
                }
                const int before = (int)(g->call<uint32_t>(context, render_config) & 0xff);
                if (before != value) {
                    st->call<void*>(context, render_config, value);
                }
                const int after = (int)(g->call<uint32_t>(context, render_config) & 0xff);
                log += fmt::format(" {} {}->{};", label, before, after);
            };
            set_i("get_AOSetting", "set_AOSetting", 5, "AO (5=NONE)");
            set_i("get_SSRSetting", "set_SSRSetting", 0, "SSR (0=OFF)");
            set_i("get_BloomEnable", "set_BloomEnable", 0, "Bloom");
            set_i("get_ChromaticAberration", "set_ChromaticAberration", 0, "ChromaticAberration");
            set_i("get_FilmGrainEnable", "set_FilmGrainEnable", 0, "FilmGrain");
            set_i("get_DepthOfFiledEnable", "set_DepthOfFiledEnable", 0, "DepthOfField");
            if (preset != 0) {
                set_i("get_MotionBlurEnable", "set_MotionBlurEnable", 0, "MotionBlur");
                set_i("get_VSync", "set_VSync", 0, "VSync");
                auto& ms = sf6vr::Menu::get().s;
                ms.screen_shake = 0; ms.win_filter = 0; ms.letterbox = 0; // the game effects the mod's rows control
                log += " mod rows Screen shake/Screen filter/Letterbox Off; TAA stays forced on;";
                if (preset == 2) {
                    set_i("get_ShadowQuality", "set_ShadowQuality", 0, "Shadow (0=lowest)");
                    set_i("get_ContactShadowSetting", "set_ContactShadowSetting", 0, "ContactShadow (0=off)");
                }
                sf6vr::Menu::get().changed(preset == 2 ? "best VR performance" : "VR baseline");
            }
            spdlog::info("[SF6VR] EFFECTS off {}:{}", preset == 2 ? "(Load best VR performance)" : preset == 1 ? "(Load VR baseline)" : "at VR start", log);
            spdlog::info("[SF6VR] GAMESET VSync {} MotionBlur {} AntiAliasing {} Texture {} Mesh {} Shadow {} SSSS {} ContactShadow {} ImageQualityRate {:.2f} Upscale {}",
                get_i("get_VSync") & 0xff, get_i("get_MotionBlurEnable") & 0xff, get_i("get_AntiAliasing"), get_i("get_TextureQuality"), get_i("get_MeshQuality"),
                get_i("get_ShadowQuality"), get_i("get_SSSSSetting"), get_i("get_ContactShadowSetting"),
                [&]() { auto m = render_config_t->get_method("get_ImageQualityRate"); return m ? m->call<float>(context, render_config) : -1.0f; }(),
                get_i("get_UpscaleType"));
        }
    }

    static const auto is_sf6 = utility::get_module_path(utility::get_executable())->find("StreetFighter") != std::string::npos;

    if (!is_sf6 && m_force_fps_settings->value() && get_framerate_setting_method != nullptr && set_framerate_setting_method != nullptr) {
        const auto framerate_setting = get_framerate_setting_method->call<via::render::RenderConfig::FramerateType>(context, render_config);

        // Allow FPS to go above 60
        if (framerate_setting != via::render::RenderConfig::FramerateType::VARIABLE) {
            set_framerate_setting_method->call<void*>(context, render_config, via::render::RenderConfig::FramerateType::VARIABLE);
            spdlog::info("[VR] Set framerate to variable");
        }
    }
    
    // get_MaxFps on application
    if (!is_sf6 && m_force_fps_settings->value() && application->get_max_fps() <  600.0f) {
        application->set_max_fps(600.0f);
        spdlog::info("[VR] Max FPS set to {}", 600.0f);
    }

    // SF6VR build 11 (Steve's issue 1): after a win the game turns the stage gray with brush strokes and a hex screen on the
    // winner through the main camera's via.render.CustomFilterBeforeTransparent. It is a screen-space filter, so in the headset
    // it looked glued to the face. RigB: disabling that component on the result screen brings the colours back (yc_sheet.jpg).
    // The component is also on during fights, so it is only switched off while a result screen GUI draws, and put back after.
    if (sdk::GameIdentity::get().is_sf6()) {
        static auto filter_t = sdk::find_type_definition("via.render.CustomFilterBeforeTransparent");
        // The result GUIs (ResultMenu_1P, ResultTitle) also draw, hidden, during fights, so they cannot tell the result screen
        // apart (RigB: WINFILTER held off in a fresh fight). The filter is screen space wherever the game uses it, so Off holds
        // it off everywhere.
        const bool result_up = std::chrono::steady_clock::now() - g_sf6_result_seen < std::chrono::milliseconds(500);
        const bool want_off = sf6vr::Menu::get().s.win_filter == 0;
        // The game turns the filter on after the result GUIs appear, so it is held off on every frame of the result screen.
        if ((want_off || g_sf6_win_filter_off) && filter_t != nullptr) {
            auto cam = sdk::get_primary_camera();
            auto go = cam != nullptr ? cam->get_game_object() : nullptr;
            auto comp = (go != nullptr && go->get_transform() != nullptr) ? go->get_transform()->find(filter_t->get_type()) : nullptr;
            if (comp != nullptr) {
                const bool enabled = sdk::call_object_func<bool>(comp, "get_Enabled", context, comp);
                if (want_off && enabled) {
                    sdk::call_object_func<void*>(comp, "set_Enabled", context, comp, false);
                }
                if (!want_off) {
                    sdk::call_object_func<void*>(comp, "set_Enabled", context, comp, true);
                }
                if (want_off != g_sf6_win_filter_off) {
                    spdlog::info("[SF6VR] WINFILTER {} (result screen {}, menu {})", want_off ? "held off" : "back on", result_up, sf6vr::Menu::get().s.win_filter == 0 ? "Off" : "On");
                }
            }
            g_sf6_win_filter_off = want_off;
        }
    }

    // SF6VR build 15 (Steve: black bars top and bottom while the fighters walk in before a fight). The bars are the main
    // camera's via.render.LDRPostProcess ImagePlane (an image drawn over the whole screen; RigB: Enabled true in the intro,
    // false in fights; switching it off in the intro removed the bars and kept the colours). Letterbox Off holds it off.
    if (sdk::GameIdentity::get().is_sf6() && sf6vr::Menu::get().s.letterbox == 0) {
        static auto ldr_t = sdk::find_type_definition("via.render.LDRPostProcess");
        auto cam = sdk::get_primary_camera();
        auto go = cam != nullptr ? cam->get_game_object() : nullptr;
        auto ldr = (ldr_t != nullptr && go != nullptr && go->get_transform() != nullptr) ? go->get_transform()->find(ldr_t->get_type()) : nullptr;
        if (ldr != nullptr) {
            auto plane = sdk::call_object_func<::REManagedObject*>(ldr, "get_ImagePlane", context, ldr);
            if (plane != nullptr && sdk::call_object_func<bool>(plane, "get_Enabled", context, plane)) {
                sdk::call_object_func<void*>(plane, "set_Enabled", context, plane, false);
                static uint32_t n = 0;
                if ((n++ % 200) == 0) {
                    spdlog::info("[SF6VR] LETTERBOX image plane held off ({} times so far)", n);
                }
            }
        }
    }

    // SF6VR build 16 (standards "Camera shake off"): SF6's own Screen Shake option is app.OptionManager.ValueDataList entry
    // TypeId 490 (app.Option.ValueType.DisplayVibration); Value 0 = On (RigB's menu showed On with 0), 1 = Off. Screen shake =
    // Off holds it at 1, checked once a second. The game's option is changed only while the mod runs it this way (log SHAKE).
    if (sdk::GameIdentity::get().is_sf6()) {
        static auto s_next = std::chrono::steady_clock::now();
        if (std::chrono::steady_clock::now() >= s_next) {
            s_next = std::chrono::steady_clock::now() + std::chrono::seconds(1);
            const int want = sf6vr::Menu::get().s.screen_shake == 0 ? 1 : 0;
            // v1.0.2: TypeId 742 (app.Option.ValueType.WTBattleFrameFix) = "Limit World Tour Battles to 30 FPS"; Value 1 = Off,
            // 0 = On (seen in the game's own Graphics menu on RigB, RE_NOTES 2026-12-01). Held at 1 while the "World Tour fights
            // 30 FPS" row is Off (wt_battle_limit 0).
            const bool hold_wt30 = sf6vr::Menu::get().s.wt_battle_limit == 0;
            auto om = sdk::get_managed_singleton<::REManagedObject>("app.OptionManager");
            auto lst = om != nullptr ? *sdk::get_object_field<::REManagedObject*>(om, "ValueDataList") : nullptr;
            if (lst != nullptr) {
                const int n = sdk::call_object_func<int>(lst, "get_Count", context, lst);
                for (int i = 0; i < n; ++i) {
                    auto d = sdk::call_object_func<::REManagedObject*>(lst, "get_Item", context, lst, i);
                    if (d == nullptr) continue;
                    const int type_id = *sdk::get_object_field<int32_t>(d, "TypeId");
                    auto v = sdk::get_object_field<int32_t>(d, "Value");
                    if (v == nullptr) continue;
                    if (type_id == 490 && *v != want) {
                        spdlog::info("[SF6VR] SHAKE the game's Screen Shake option {} -> {} ({})", *v, want, want == 1 ? "Off" : "On");
                        *v = want;
                    } else if (type_id == 742 && hold_wt30 && *v != 1) {
                        spdlog::info("[SF6VR] WT30 the game's Limit World Tour Battles to 30 FPS option {} -> 1 (Off)", *v);
                        *v = 1;
                    }
                }
            }
        }
    }

    // SF6VR build 11 had a Textures row (Renderer DisableStreamingTexture true, TextureLoadLevelCutBias 0). Steve, build 12:
    // no visible change in the headset, so build 13 removed it; the game's own streaming runs (RE_NOTES 2026-11-29).

    // SF6VR build 10 (Steve's issue 4): SF6 dithers skin, cloth and shadows and relies on TAA to smooth them; with praydog's
    // forced TAA off they showed as a crosshatch grid in the headset. RigB: TAA on removes the grid, both eyes still match
    // (stereo check dy 0), 72 pairs a second. So SF6 forces TAA on instead (the game's own setting is ignored while VR runs).
    if (sdk::GameIdentity::get().is_sf6() && get_antialiasing_method != nullptr && set_antialiasing_method != nullptr) {
        const auto antialiasing = get_antialiasing_method->call<via::render::RenderConfig::AntiAliasingType>(context, render_config);
        if (!sf6lab::Lab::get().taa_on.load()) {
            if (antialiasing != via::render::RenderConfig::AntiAliasingType::NONE) {
                set_antialiasing_method->call<void*>(context, render_config, via::render::RenderConfig::AntiAliasingType::NONE);
                spdlog::info("[SF6LAB] TAA forced off (lab)");
            }
        } else if (antialiasing != via::render::RenderConfig::AntiAliasingType::TAA && antialiasing != via::render::RenderConfig::AntiAliasingType::FXAA_TAA) {
            set_antialiasing_method->call<void*>(context, render_config, via::render::RenderConfig::AntiAliasingType::TAA);
            spdlog::info("[SF6VR] TAA forced on (was {})", (int)antialiasing);
        }
    } else if (m_force_aa_settings->value() && get_antialiasing_method != nullptr && set_antialiasing_method != nullptr) {
        const auto antialiasing = get_antialiasing_method->call<via::render::RenderConfig::AntiAliasingType>(context, render_config);

        // Disable TAA
        switch (antialiasing) {
            case via::render::RenderConfig::AntiAliasingType::TAA: [[fallthrough]];
            case via::render::RenderConfig::AntiAliasingType::FXAA_TAA:
                set_antialiasing_method->call<void*>(context, render_config, via::render::RenderConfig::AntiAliasingType::NONE);
                spdlog::info("[VR] TAA disabled");
                break;
            default:
                break;
        }
    }

    if (m_force_lensdistortion_settings->value() && get_lens_distortion_setting_method != nullptr && set_lens_distortion_setting_method != nullptr) {
        const auto lens_distortion_setting = get_lens_distortion_setting_method->call<via::render::RenderConfig::LensDistortionSetting>(context, render_config);

        // Disable lens distortion
        if (lens_distortion_setting != via::render::RenderConfig::LensDistortionSetting::OFF) {
            set_lens_distortion_setting_method->call<void*>(context, render_config, via::render::RenderConfig::LensDistortionSetting::OFF);
            spdlog::info("[VR] Lens distortion disabled");
        }
    }

    if (m_force_motionblur_settings->value() && get_motion_blur_enable_method != nullptr && set_motion_blur_enable_method != nullptr) {
        const auto is_motion_blur_enabled = get_motion_blur_enable_method->call<bool>(context, render_config);

        // Disable motion blur
        if (is_motion_blur_enabled) {
            set_motion_blur_enable_method->call<void*>(context, render_config, false);
            spdlog::info("[VR] Motion blur disabled");
        }
    }

    if (m_force_vsync_settings->value() && get_vsync_method != nullptr && set_vsync_method != nullptr) {
        if (!sdk::GameIdentity::get().is_mhrise()) {
            const auto vsync = get_vsync_method->call<bool>(context, render_config);

            // Disable vsync
            if (vsync) {
                set_vsync_method->call<void*>(context, render_config, false);
                spdlog::info("[VR] VSync disabled");
            }
        } else {
            // We are only calling set_vsync instead of checking with get_vsync in MHRise
            // because get_VSync has some insane code protection on it for some reason
            // which would increase frametimes to 15+
            set_vsync_method->call<void*>(context, render_config, false);
        }
    }

    if (m_force_volumetrics_settings->value() && get_transparent_buffer_quality_method != nullptr && set_transparent_buffer_quality_method != nullptr) {
        const auto transparent_buffer_quality = get_transparent_buffer_quality_method->call<via::render::RenderConfig::Quality>(context, render_config);

        // Disable volumetrics
        if (transparent_buffer_quality != via::render::RenderConfig::Quality::NONE) {
            set_transparent_buffer_quality_method->call<void*>(context, render_config, via::render::RenderConfig::Quality::NONE);
            spdlog::info("[VR] Volumetrics disabled");
        }
    }

    if (m_force_lensflares_settings->value() && get_lensflare_enable_method != nullptr && set_lensflare_enable_method != nullptr) {
        const auto is_lensflare_enabled = get_lensflare_enable_method->call<bool>(context, render_config);

        // Disable lensflares
        if (is_lensflare_enabled) {
            set_lensflare_enable_method->call<void*>(context, render_config, false);
            spdlog::info("[VR] Lensflares disabled");
        }
    }

    if (get_hdrmode_method != nullptr && set_hdrmode_method != nullptr) {
        // static
        const auto is_hdr_enabled = get_hdrmode_method->call<bool>(context);

        // Disable HDR
        if (is_hdr_enabled) {
            set_hdrmode_method->call<void*>(context, false);
            
            if (set_hdr_display_mode_enable_method != nullptr) {
                set_hdr_display_mode_enable_method->call<void*>(context, false);
            }

            spdlog::info("[VR] HDR disabled");
        }
    }

    if (get_colorspace_method != nullptr && set_colorspace_method != nullptr) {
        const auto is_hdr_enabled = get_colorspace_method->call<via::render::ColorSpace>(context, render_config) == via::render::ColorSpace::HDR10;

        if (is_hdr_enabled) {
            set_colorspace_method->call<void*>(context, render_config, via::render::ColorSpace::HDTV);
            spdlog::info("[VR] HDR disabled (ColorSpace)");
        }
    }

    if (m_force_dynamic_shadows_settings->value() && get_dynamic_shadow_enable_method != nullptr && set_dynamic_shadow_enable_method != nullptr) {
        const auto is_dynamic_shadow_enabled = get_dynamic_shadow_enable_method->call<bool>(context, render_config);

        // Enable dynamic shadows
        if (!is_dynamic_shadow_enabled) {
            set_dynamic_shadow_enable_method->call<void*>(context, render_config, true);
            spdlog::info("[VR] Dynamic shadows enabled");
        }
    }


    // Causes crashes on D3D11.
    if (!is_sf6 && g_framework->get_renderer_type() == REFramework::RendererType::D3D12 && m_enable_asynchronous_rendering->value()) {
        if (get_delay_render_enable_method != nullptr && set_delay_render_enable_method != nullptr) {
            const auto is_delay_render_enabled = get_delay_render_enable_method->call<bool>(context);

            if (is_delay_render_enabled == true) {
                set_delay_render_enable_method->call<void*>(context, !m_enable_asynchronous_rendering->value());
                spdlog::info("[VR] Delay render modified");
            }
        }
    } else if (is_sf6) {
        // Must be on in SF6 or left eye gets stuck (praydog). SF6VR lab: "delayrender 0" turns it off to test whether the
        // right eye's one-tick-old moving objects come from delayed rendering.
        if (set_delay_render_enable_method != nullptr) {
            static bool s_last = true;
            const bool want = sf6lab::Lab::get().delay_render.load();
            set_delay_render_enable_method->call<void*>(context, want);
            if (want != s_last) {
                s_last = want;
                spdlog::info("[SF6LAB] DelayRenderEnable set to {}", want);
            }
        }
    }

    if (sdk::GameIdentity::get().is_re7()) {
        auto camera = sdk::get_primary_camera();

        if (camera == nullptr) {
            return;
        }

        auto camera_game_object = camera->get_game_object();

        if (camera_game_object == nullptr) {
            return;
        }
    
        auto camera_transform = camera_game_object->get_transform();

        if (camera_transform == nullptr) {
            return;
        }

        auto get_type = [](std::string name) {
            auto tdef = sdk::find_type_definition(name);
            return tdef->get_type();
        };

        static auto effect_player_t = get_type("via.effect.EffectPlayer");
        static auto hide_effect_for_vr_t = get_type(game_namespace("EPVStandard.HideEffectForVR"));

        // Do not draw the game object if it is hidden for VR (this was there for the original PSVR release i guess)
        for (auto child = camera_transform->get_child(); child != nullptr; child = child->get_child()) {
            if (child->find(effect_player_t) != nullptr) {
                if (child->find(hide_effect_for_vr_t) != nullptr) {
                    auto game_object = child->get_game_object();

                    game_object->set_shouldDraw(false);
                    //sdk::call_object_func<void*>(game_object, "set_Draw", sdk::get_thread_context(), game_object, false);
                }
            }
        }
    }
}

void VR::fix_temporal_effects() {
    // this is SO DUMB!!!!!
    const auto camera = sdk::get_primary_camera();

    if (camera == nullptr) {
        return;
    }
    
    static auto render_output_type = sdk::find_type_definition("via.render.RenderOutput")->get_type();
    auto render_output_component = camera->find(render_output_type);

    if (render_output_component == nullptr) {
        return;
    }

    if (!get_runtime()->ready() || m_disable_temporal_fix) {
        sdk::call_object_func_easy<void*>(render_output_component, "set_DistortionType", 0); // None
        return;
    }

    if (m_frame_count % 2 == m_left_eye_interval) {
        sdk::call_object_func_easy<void*>(render_output_component, "set_DistortionType", 1); // left
    } else {
        sdk::call_object_func_easy<void*>(render_output_component, "set_DistortionType", 2); // right
    }
}

int32_t VR::get_frame_count() const {
    return get_game_frame_count();
}

int32_t VR::get_game_frame_count() const {
    static auto renderer_type = sdk::find_type_definition("via.render.Renderer");

    if (renderer_type == nullptr) {
        renderer_type = sdk::find_type_definition("via.render.Renderer");
        spdlog::warn("VR: Failed to find renderer type, trying again next time");
        return 0;
    }

    auto renderer = renderer_type->get_instance();

    if (renderer == nullptr) {
        return 0;
    }

    static auto get_render_frame_method = renderer_type->get_method("get_RenderFrame");

    return get_render_frame_method->call<int32_t>(sdk::get_thread_context(), renderer);
}

float VR::get_standing_height() {
    std::shared_lock _{ get_runtime()->pose_mtx };

    return m_standing_origin.y;
}

Vector4f VR::get_standing_origin() {
    std::shared_lock _{ get_runtime()->pose_mtx };

    return m_standing_origin;
}

void VR::set_standing_origin(const Vector4f& origin) {
    std::unique_lock _{ get_runtime()->pose_mtx };
    
    m_standing_origin = origin;
}

glm::quat VR::get_rotation_offset() {
    std::shared_lock _{ m_rotation_mtx };

    return m_rotation_offset;
}

void VR::set_rotation_offset(const glm::quat& offset) {
    std::unique_lock _{ m_rotation_mtx };

    m_rotation_offset = offset;
}

void VR::recenter_view() {
    const auto new_rotation_offset = glm::normalize(glm::inverse(utility::math::flatten(glm::quat{get_rotation(0)})));

    set_rotation_offset(new_rotation_offset);
}

glm::quat VR::get_gui_rotation_offset() {
    std::shared_lock _{ m_gui_mtx };

    return m_gui_rotation_offset;
}

void VR::set_gui_rotation_offset(const glm::quat& offset) {
    std::unique_lock _{ m_gui_mtx };

    m_gui_rotation_offset = offset;
}

void VR::recenter_gui(const glm::quat& from) {
    const auto new_gui_offset = glm::normalize(glm::inverse(utility::math::flatten(from)));
    set_gui_rotation_offset(new_gui_offset);
}

Vector4f VR::get_current_offset() {
    if (!is_hmd_active()) {
        return Vector4f{};
    }

    std::shared_lock _{ get_runtime()->eyes_mtx };

    if (m_frame_count % 2 == m_left_eye_interval) {
        //return Vector4f{m_eye_distance * -1.0f, 0.0f, 0.0f, 0.0f};
        return get_runtime()->eyes[vr::Eye_Left][3];
    }
    
    return get_runtime()->eyes[vr::Eye_Right][3];
    //return Vector4f{m_eye_distance, 0.0f, 0.0f, 0.0f};
}

Matrix4x4f VR::get_current_eye_transform(bool flip) {
    if (!is_hmd_active()) {
        return glm::identity<Matrix4x4f>();
    }

    std::shared_lock _{get_runtime()->eyes_mtx};

    auto mod_count = flip ? m_right_eye_interval : m_left_eye_interval;

    // SF6VR build 12 (Fighter size): the eye offsets are scaled by 1 / size, so at 200% the game sees eyes half as far apart
    // and the world looks twice as big; head movement is scaled the same way in apply_hmd_transform.
    auto eye = (m_frame_count % 2 == mod_count) ? get_runtime()->eyes[vr::Eye_Left] : get_runtime()->eyes[vr::Eye_Right];
    const auto k = sf6_world_scale_factor();
    eye[3] = Vector4f{Vector3f{eye[3]} * k, 1.0f};
    return eye;
}

Matrix4x4f VR::get_current_projection_matrix(bool flip) {
    if (!is_hmd_active()) {
        return glm::identity<Matrix4x4f>();
    }

    std::shared_lock _{get_runtime()->eyes_mtx};

    auto mod_count = flip ? m_right_eye_interval : m_left_eye_interval;

    if (m_frame_count % 2 == mod_count) {
        return get_runtime()->projections[(uint32_t)VRRuntime::Eye::LEFT];
    }

    return get_runtime()->projections[(uint32_t)VRRuntime::Eye::RIGHT];
}

void VR::on_pre_imgui_frame() {
    if (!get_runtime()->ready()) {
        return;
    }

    m_overlay_component.on_pre_imgui_frame();
}

void VR::on_present() {
    if ((m_render_frame_count + 1) % 2 == m_left_eye_interval) {
        ResetEvent(m_present_finished_event);
    }

    auto runtime = get_runtime();

    if (!get_runtime()->loaded) {
        return;
    }

    auto openvr = get_runtime<runtimes::OpenVR>();

    if (runtime->is_openvr()) {
        if (openvr->got_first_poses) {
            const auto hmd_activity = openvr->hmd->GetTrackedDeviceActivityLevel(vr::k_unTrackedDeviceIndex_Hmd);
            auto hmd_active = hmd_activity == vr::k_EDeviceActivityLevel_UserInteraction || hmd_activity == vr::k_EDeviceActivityLevel_UserInteraction_Timeout;

            if (hmd_active) {
                openvr->last_hmd_active_time = std::chrono::system_clock::now();
            }

            const auto now = std::chrono::system_clock::now();

            if (now - openvr->last_hmd_active_time <= std::chrono::seconds(5)) {
                hmd_active = true;
            }

            openvr->is_hmd_active = hmd_active;

            // upon headset re-entry, reinitialize OpenVR
            if (openvr->is_hmd_active && !openvr->was_hmd_active) {
                openvr->wants_reinitialize = true;
            }

            openvr->was_hmd_active = openvr->is_hmd_active;

            if (!is_hmd_active()) {
                return;
            }
        } else {
            openvr->is_hmd_active = true; // We need to force out an initial WaitGetPoses call
            openvr->was_hmd_active = true;
        }
    }

    // attempt to fix crash when reinitializing openvr
    std::scoped_lock _{m_openvr_mtx};
    m_submitted = false;

    const auto renderer = g_framework->get_renderer_type();
    vr::EVRCompositorError e = vr::EVRCompositorError::VRCompositorError_None;

    if (renderer == REFramework::RendererType::D3D11) {
        // if we don't do this then D3D11 OpenXR freezes for some reason.
        if (!runtime->got_first_sync) {
            runtime->synchronize_frame();
            runtime->update_poses();
        }

        m_is_d3d12 = false;
        e = m_d3d11.on_frame(this);
    } else if (renderer == REFramework::RendererType::D3D12) {
        m_is_d3d12 = true;
        e = m_d3d12.on_frame(this);
    }

    // force a waitgetposes call to fix this...
    if (e == vr::EVRCompositorError::VRCompositorError_AlreadySubmitted && runtime->is_openvr()) {
        openvr->got_first_poses = false;
        openvr->needs_pose_update = true;
    }

    m_last_frame_count = m_render_frame_count;

    if (m_submitted || runtime->needs_pose_update) {
        if (m_submitted) {
            m_overlay_component.on_post_compositor_submit();

            if (runtime->is_openvr()) {
                //vr::VRCompositor()->SetExplicitTimingMode(vr::VRCompositorTimingMode_Explicit_ApplicationPerformsPostPresentHandoff);
                vr::VRCompositor()->PostPresentHandoff();
            }
        }

        runtime->needs_pose_update = true;
        m_submitted = false;
    }

    if ((m_render_frame_count + 1) % 2 == m_left_eye_interval) {
        SetEvent(m_present_finished_event);
    }
}

void VR::on_post_present() {
    auto runtime = get_runtime();

    if (!get_runtime()->loaded) {
        return;
    }

    const auto renderer = g_framework->get_renderer_type();

    if (renderer == REFramework::RendererType::D3D12) {
        m_d3d12.on_post_present(this);
    }
}

void VR::on_update_transform(RETransform* transform) {
    
}

void VR::on_update_camera_controller(RopewayPlayerCameraController* controller) {
    // get headset rotation
    /*const auto& headset_pose = m_game_poses[0];

    if (!headset_pose.bPoseIsValid) {
        return;
    }

    auto headset_matrix = Matrix4x4f{ *(Matrix3x4f*)&headset_pose.mDeviceToAbsoluteTracking };
    auto headset_rotation = glm::extractMatrixRotation(glm::rowMajor4(headset_matrix));

    headset_rotation *= get_current_rotation_offset();

    *(glm::quat*)&controller->worldRotation = glm::quat{ headset_rotation  };

    controller->worldPosition += get_current_offset();*/
}

struct GUIRestoreData {
    REComponent* element{nullptr};
    REComponent* view{nullptr};
    Vector4f original_position{ 0.0f, 0.0f, 0.0f, 1.0f };
    via::gui::ViewType view_type{ via::gui::ViewType::Screen };
    bool overlay{false};
    bool detonemap{true};
};

thread_local std::vector<std::unique_ptr<GUIRestoreData>> g_elements_to_reset{};

bool VR::on_pre_gui_draw_element(REComponent* gui_element, void* primitive_context) {
    inside_gui_draw = true;

    if (!get_runtime()->ready()) {
        return true;
    }

    auto game_object = gui_element->get_game_object();

    if (game_object != nullptr && game_object->get_transform() != nullptr) {
        auto context = sdk::get_thread_context();
        const auto& gi = sdk::GameIdentity::get();

        const auto name = game_object->get_name();
        const auto name_hash = utility::hash(name);

        // SF6VR build 11: the result screen is up while these GUIs draw (win screen filter switch, disable_bad_effects)
        if (name_hash == "ResultMenu_1P"_fnv || name_hash == "ResultTitle"_fnv) {
            g_sf6_result_seen = std::chrono::steady_clock::now();
        }

        // SF6VR lab: GUI names and skipping (black panel hunt)
        if (!sf6lab::Lab::get().gui_should_draw(name)) {
            return false;
        }
        if (sf6lab::Lab::get().gui_keep_screen(name)) {
            return true;
        }

        switch (name_hash) {
        // Don't mess with this, causes weird black boxes on the sides of the screen
        case "GUI_PillarBox"_fnv:
        case "GUIEventPillar"_fnv:
        // These allow the cutscene transitions to display (fade to black)
        case "BlackFade"_fnv:
        case "WhiteFade"_fnv:
        case "Fade_In_Out_Black"_fnv:
        case "Fade_In_Out_White"_fnv:
        case "FadeInOutBlack"_fnv:
        case "FadeInOutWhite"_fnv:
        case "GUIBlackMask"_fnv:
        case "fade"_fnv: // SF6VR: SF6's fade to black stays a screen overlay (as a world panel it was a black rectangle in front of the player)
        case "GenomeCodexGUI"_fnv:
        case "sm42_020_keystrokeDevice01A_gimmick"_fnv: // this one is the keypad in the locker room...
            return true;

        // the weird buggy overlay in the inventory
        case "GuiBack"_fnv:
            if (gi.is_re2() || gi.is_re3()) {
                return false;
            }
            break;

        case "Gui_ui2510"_fnv: // Black bars in cutscenes
            if (gi.is_re4()) {
                return false;
            }
            break;

        case "Gui_ui0440"_fnv: // Black bars in cutscenes
            if (gi.is_re9()) {
                game_object->set_shouldDraw(false);
                return false;
            }
            break;

        case "ui0199"_fnv: // weird black bars in Kunitsu-Gami
            if (gi.tdb_ver() >= 73) {
                return false;
            }
            break;

        default:
            break;
        };

        // Certain UI elements we want to remove when in VR (FirstPerson enabled)
        if ((gi.is_re2() || gi.is_re3()) && std::chrono::steady_clock::now() - m_last_crosshair_hide > std::chrono::seconds(1)) {
            auto& fp = FirstPerson::get();

            if (fp->is_enabled() && fp->will_be_used()) {
                const auto has_motion_controls = this->is_using_controllers();

                switch(name_hash) {
                case "GUI_Reticle"_fnv: // Crosshair
                    if (has_motion_controls) {
                        return false;
                    }
                    
                    break;
                default:
                    break;
                }
            }
        }

        if (gi.is_re7()) {
            if (name_hash == "HUD"_fnv) { // not a hero
                // Stops HUD element from being stuck to the screen
                sdk::call_object_func<REComponent*>(gui_element, "set_RenderTarget", context, gui_element, nullptr);
            }
        }

        //spdlog::info("VR: on_pre_gui_draw_element: {}", name);
        //spdlog::info("VR: on_pre_gui_draw_element: {} {:x}", name, (uintptr_t)game_object);

        auto view = sdk::call_object_func<REComponent*>(gui_element, "get_View", context, gui_element);

        if (view != nullptr) {
            const auto current_view_type = sdk::call_object_func<uint32_t>(view, "get_ViewType", context, view);

            if (current_view_type == (uint32_t)via::gui::ViewType::Screen) {
                static sdk::RETypeDefinition* via_render_mesh_typedef = nullptr;

                if (via_render_mesh_typedef == nullptr) {
                    via_render_mesh_typedef = sdk::find_type_definition("via.render.Mesh");

                    // wait
                    if (via_render_mesh_typedef == nullptr) {
                        return true;
                    }
                }

                // we don't want to mess with any game object that has a mesh
                // because it might be something physical in the game world
                // that the player can interact with
                if (game_object->get_transform()->find(via_render_mesh_typedef->get_type()) != nullptr) {
                    return true;
                }

                static auto ui_world_pos_attach_typedef = sdk::find_type_definition("app.UIWorldPosAttach");

                auto ui_scale = m_ui_scale_option->value();
                const auto world_ui_scale = m_world_ui_scale_option->value();

                auto& restore_data = g_elements_to_reset.emplace_back(std::make_unique<GUIRestoreData>());
                auto original_game_object_pos = sdk::get_transform_position(game_object->get_transform());

                restore_data->element = gui_element;
                restore_data->view = view;
                restore_data->original_position = original_game_object_pos;
                restore_data->overlay = sdk::call_object_func<bool>(view, "get_Overlay", context, view);
                restore_data->detonemap = sdk::call_object_func<bool>(view, "get_Detonemap", context, view);
                restore_data->view_type = (via::gui::ViewType)current_view_type;

                original_game_object_pos.w = 0.0f;

                // Set view type to world
                sdk::call_object_func<void*>(view, "set_ViewType", context, view, (uint32_t)via::gui::ViewType::World);

                // Set overlay = true (fixes double vision in VR)
                sdk::call_object_func<void*>(view, "set_Overlay", context, view, true);

                // Set detonemap = true (fixes weird tint)
                sdk::call_object_func<void*>(view, "set_Detonemap", context, view, true);

                // Go through the children until we hit a blur filter
                // And then remove it
                /*for (auto child = sdk::call_object_func<REComponent*>(view, "get_Child", sdk::get_thread_context(), view); child != nullptr; child = sdk::call_object_func<REComponent*>(child, "get_Child", sdk::get_thread_context(), child)) {
                    if (child->is_a("via.gui.BlurFilter")) {
                        // Call remove()
                        sdk::call_object_func<void*>(child, "remove", sdk::get_thread_context(), child);
                        break;
                    }
                }*/

                auto camera = sdk::get_primary_camera();

                // Set the gui element's position to be in front of the camera
                if (camera != nullptr) {
                    auto camera_object = camera->get_game_object();

                    if (camera_object != nullptr && camera_object->get_transform() != nullptr) {
                        auto& gui_matrix = game_object->get_transform()->get_world_transform();
                        auto child = sdk::call_object_func<REManagedObject*>(view, "get_Child", context, view);

                        auto fix_2d_position = [&](const Vector4f& target_position, 
                                                    bool screen_correction = true,
                                                    std::optional<float> custom_ui_scale = std::nullopt)
                        {
                            if (!custom_ui_scale) {
                                custom_ui_scale = world_ui_scale;
                            }

                            auto delta = target_position - m_render_camera_matrix[3];
                            delta.w = 0.0f;

                            auto dir = glm::normalize(delta);
                            dir.w = 0.0f;
                            
                            // make matrix from dir
                            const auto look_mat = glm::rowMajor4(glm::lookAtLH(Vector3f{}, Vector3f{ dir }, Vector3f(0.0f, 1.0f, 0.0f)));
                            const auto look_rot = glm::quat{look_mat};

                            auto new_pos = target_position;
                            new_pos.w = 1.0f;

                            gui_matrix = look_mat;
                            gui_matrix[3] = new_pos;

                            // LESSON: DO NOT CALL THESE METHODS ON THE TRANSFORM!
                            // THEY CAUSE SOME STRANGE BUGS WHEN THE GUI ELEMENT HAS A PARENT TRANSFORM!
                            // THE GUI RENDERING FUNCTIONS PERFORM ON THE WORLD MATRIX, SO THIS IS NOT NECESSARY.
                            //sdk::set_transform_position(game_object->get_transform(), new_pos);
                            //sdk::set_transform_rotation(game_object->get_transform(), look_rot);
                            
                            const auto scaled_ui_scale = *custom_ui_scale * 0.01f;
                            const auto distance = glm::length(delta);
                            const auto scale = std::clamp<float>(distance * scaled_ui_scale, 0.1f, 100.0f);

                            regenny::via::Size gui_size{};
                            sdk::call_object_func<void*>(view, "get_ScreenSize", &gui_size, context, view);
                            
                            auto fix_transform_object = [&](::REManagedObject* object) {
                                static auto transform_object_type = sdk::find_type_definition("via.gui.TransformObject");

                                if (object == nullptr) {
                                    return;
                                }

                                const auto t = object->get_type_definition();

                                if (t == nullptr || !t->is_a(transform_object_type)) {
                                    return;
                                }

                                //sdk::call_object_func<void*>(object, "set_ResolutionAdjust", context, object, true);

                                if (screen_correction) {
                                    Vector3f half_size{ gui_size.w / 2.0f, gui_size.h / 2.0f, 0.0f };
                                    sdk::call_object_func<void*>(object, "set_Position", context, object, &half_size);
                                }

                                //Vector4f new_scale{ scale, scale, scale, 1.0f };
                                const auto old_scale = sdk::call_object_func_easy<Vector4f>(object, "get_Scale");
                                Vector4f new_scale{ old_scale.y, old_scale.y, old_scale.z, 1.0f };
                                sdk::call_object_func<void*>(object, "set_Scale", context, object, &new_scale);
                            };

                            for (auto c = child; c != nullptr; c = sdk::call_object_func<REManagedObject*>(c, "get_Next", context, c)) {
                                fix_transform_object(c);
                            }

                            // Fix for other kinds of world pos attach elements.
                            if (gi.is_re7()) {
                                if (name_hash == "InteractOperationCursor"_fnv) {
                                    auto world_pos_attach_comp = game_object->get_transform()->find(ui_world_pos_attach_typedef->get_type());

                                    // Fix the world position of the gui element
                                    if (world_pos_attach_comp != nullptr) {
                                        auto target_cache = sdk::get_object_field<::REManagedObject*>(world_pos_attach_comp, "_TargetGUIElem");

                                        if (target_cache != nullptr && *target_cache != nullptr) {
                                            auto element = sdk::get_object_field<::REManagedObject*>(*target_cache, "_Element");

                                            if (element != nullptr && *element != nullptr) {
                                                Vector3f zero_size{ 0.0f, 0.0f, 0.0f };
                                                sdk::call_object_func<void*>(*element, "set_Position", context, *element, &zero_size);
                                            }
                                        }
                                    }
                                }
                            }

                            gui_matrix = glm::scale(gui_matrix, Vector3f{ scale, scale, scale });
                        };

                        auto camera_transform = camera_object->get_transform();

                        Matrix4x4f sf6_steady_matrix{};
                        if (sf6_steady_on() && g_sf6_steady_init) { // SF6VR build 14: the HUD stays with the steady view
                            sf6_steady_matrix = Matrix4x4f{g_sf6_steady_rot};
                            sf6_steady_matrix[3] = g_sf6_steady_pos;
                        }
                        const auto& camera_matrix = (sf6_steady_on() && g_sf6_steady_init) ? sf6_steady_matrix : m_original_camera_matrix;
                        const auto& camera_position = camera_matrix[3];

                        glm::quat wanted_rotation{};
                        
                        bool wants_face_glue = false;
                        auto ui_distance = m_ui_distance_option->value();

                        switch (name_hash) {
                        case "damage_ui2102"_fnv:
                        case "NightVision_Filter"_fnv:
                            wants_face_glue = true;
                            break;
                        default:
                            break;
                        };

                        float right_world_adjust{};

                        switch (name_hash) {
                        case "GuiFront"_fnv:
                        case "GUI_Pause"_fnv:
                        case "GUIPause"_fnv:
                        case "GUIMapBg"_fnv:
                        case "BG"_fnv:
                            ui_distance += 0.1f; // give everything a little pop in the inventory.
                            break;
                        case "GUI_MapBG"_fnv:
                        case "GUI_Map"_fnv:
                        case "GUI_MapGrid"_fnv:
                        case "GUIMap"_fnv:
                        case "GUIMapIcon"_fnv:
                            ui_distance -= 0.025f; // give everything a little pop in the inventory.
                            break;
                        case "GuiCaption"_fnv:
                        case "GUIInventory"_fnv:
                        case "GUIInventoryCraft"_fnv:
                        case "GUIInventoryKeyItem"_fnv:
                        case "GUIInventoryTreasure"_fnv:
                        case "GUIBinder"_fnv:
                        case "GUIEquip"_fnv:
                            ui_distance -= 0.1f; // give everything a little pop in the inventory.
                            break;
                        case "GUI_RemainingBullet"_fnv:
                            right_world_adjust = 0.15f;
                            break;
                        case "GUI_Reticle"_fnv:
                        case "ReticleGUI"_fnv:
                        case "GUIReticle"_fnv:
                            ui_distance = 5.0f;
                            ui_scale = 2.0f;
                            break;
                        case "hud_hunterwirewindow"_fnv:
                            ui_distance = 10.0f;
                            ui_scale = 1.0f;
                            break;
                        default:
                            break;
                        }

                        // SF6VR: the HUD rows of the mod menu (size, left/right, up/down, distance, Fixed / Follows head).
                        // Fixed = praydog's placement, anchored to the game camera (the view without the head's movement);
                        // Follows head = anchored to the rendered camera, head included.
                        float sf6_up_adjust = 0.0f;
                        bool sf6_follow_head = false;
                        if (sdk::GameIdentity::get().is_sf6() && !wants_face_glue) {
                            const auto& hs = sf6vr::Menu::get().s;
                            ui_distance = hs.hud_dist;
                            ui_scale = m_ui_scale_option->value() / (std::max)(hs.hud_size, 0.1f);
                            right_world_adjust = hs.hud_x;
                            sf6_up_adjust = hs.hud_y;
                            sf6_follow_head = hs.hud_mode == 1;
                            right_world_adjust += sf6lab::Lab::get().hud_dx.load();
                            sf6_up_adjust += sf6lab::Lab::get().hud_dy.load();
                        }

                        if (ui_distance < 0.0f) {
                            ui_distance = 0.0f;
                        }

                        // glues the GUI to the camera rotation and position
                        if (wants_face_glue) {
                            ui_distance = 5.0f;

                            wanted_rotation = glm::extractMatrixRotation(m_render_camera_matrix) * Matrix4x4f{
                                -1, 0, 0, 0,
                                0, 1, 0, 0,
                                0, 0, -1, 0,
                                0, 0, 0, 1
                            };
                        } else {
                            const auto gui_rotation_offset = get_gui_rotation_offset();

                            wanted_rotation = glm::extractMatrixRotation(sf6_follow_head ? m_render_camera_matrix : camera_matrix) * Matrix4x4f{
                                -1, 0, 0, 0,
                                0, 1, 0, 0,
                                0, 0, -1, 0,
                                0, 0, 0, 1
                            };

                            if (m_decoupled_pitch->value()) {
                                bool is_exception = false;

                                switch (name_hash) {
                                    case "GUIReticle"_fnv:[[fallthrough]];
                                    case "ReticleGUI"_fnv:[[fallthrough]];
                                    case "GUI_Reticle"_fnv:
                                        is_exception = true;
                                        break;
                                    default:
                                        break;
                                }

                                if (!is_exception) {
                                    wanted_rotation = utility::math::flatten(wanted_rotation);
                                }
                            }

                            wanted_rotation = gui_rotation_offset * wanted_rotation;
                        }

                        const auto wanted_rotation_mat = Matrix4x4f{wanted_rotation};

                        gui_matrix = wanted_rotation_mat;
                        gui_matrix[3] = (sf6_follow_head ? m_render_camera_matrix[3] : camera_position) + (wanted_rotation_mat[2] * ui_distance) +
                            (wanted_rotation_mat[0] * right_world_adjust) + (wanted_rotation_mat[1] * sf6_up_adjust);
                        gui_matrix[3].w = 1.0f;

                        // Scales the GUI so it's not massive.
                        if (!wants_face_glue) {
                            const auto scale = 1.0f / ui_scale;
                            // SF6VR: SF6's HUD parts are tilted in 3D (health bars 50/37 degrees) for the flat GUI's own
                            // perspective; squashing the plane's depth draws them as on the monitor instead of steeply canted.
                            const auto zscale = sdk::GameIdentity::get().is_sf6() ? sf6lab::Lab::get().gui_zscale.load() : 1.0f;
                            gui_matrix = glm::scale(gui_matrix, Vector3f{ scale, scale, scale * zscale });
                        }
                        if (sf6lab::Lab::get().gui_mat_log.load() > 0) {
                            sf6lab::Lab::get().gui_mat_log--;
                            regenny::via::Size ss{};
                            sdk::call_object_func<void*>(view, "get_ScreenSize", &ss, context, view);
                            spdlog::info("[SF6LAB] GUIMAT {} frame {} pos {:.3f} {:.3f} {:.3f} fwd {:.3f} {:.3f} {:.3f} cam {:.3f} {:.3f} {:.3f} screen {}x{} scale {:.5f}",
                                name, m_frame_count, gui_matrix[3].x, gui_matrix[3].y, gui_matrix[3].z, gui_matrix[2].x, gui_matrix[2].y, gui_matrix[2].z,
                                camera_position.x, camera_position.y, camera_position.z, ss.w, ss.h, glm::length(Vector3f{gui_matrix[0]}));
                        }

                        static auto gui_driver_typedef = sdk::find_type_definition(game_namespace("GUIDriver"));
                        static auto mhrise_npc_head_message_typedef = sdk::find_type_definition(game_namespace("gui.GuiCommonNpcHeadMessage"));
                        static auto mhrise_speech_balloon_typedef = sdk::find_type_definition(game_namespace("gui.GuiCommonNpcSpeechBalloon"));
                        static auto mhrise_head_message_typedef = sdk::find_type_definition(game_namespace("gui.GuiCommonHeadMessage"));
                        static auto mhrise_otomo_head_message_typedef = sdk::find_type_definition(game_namespace("gui.GuiCommonOtomoHeadMessage"));
                        static auto kg_float_icon_behavior = sdk::find_type_definition("app.FloatIconBehavior");
                        static auto kg_general_vital_gauge_behavior = sdk::find_type_definition("app.GeneralVitalGaugeBehavior");

                        static auto gameobject_elements_list = {
                            mhrise_npc_head_message_typedef,
                            mhrise_speech_balloon_typedef,
                            mhrise_head_message_typedef,
                            mhrise_otomo_head_message_typedef,
                            kg_float_icon_behavior,
                            kg_general_vital_gauge_behavior
                        };
                        
                        // Fix position of interaction icons
                        if (name_hash == "GUI_FloatIcon"_fnv || name_hash == "RogueFloatIcon"_fnv || name_hash == "Gui_FloatIcon"_fnv) { // RE2, RE3, RE4
                            if (name_hash == "GUI_FloatIcon"_fnv || name_hash == "Gui_FloatIcon"_fnv) {
                                m_last_interaction_display = std::chrono::steady_clock::now();
                            }
                        
                            fix_2d_position(original_game_object_pos);
                        } else if(gui_driver_typedef != nullptr) { // RE8
                            auto interact_icon_comp = game_object->get_transform()->find(gui_driver_typedef->get_type());

                            if (interact_icon_comp != nullptr) {
                                auto interact_icon_object = sdk::call_object_func<REGameObject*>(interact_icon_comp, "get_attachTarget", context, interact_icon_comp);

                                if (interact_icon_object != nullptr && interact_icon_object->get_transform() != nullptr) {
                                    // call get_Position on the object
                                    Vector4f interact_icon_position{};
                                    sdk::call_object_func<Vector4f*>(interact_icon_object->get_transform(), "get_Position", &interact_icon_position, context, interact_icon_object->get_transform());

                                    fix_2d_position(interact_icon_position);
                                }
                            }
                        } else {
                            // MHRise
                            for (auto element_type : gameobject_elements_list) {
                                if (element_type == nullptr) {
                                    continue;
                                }

                                auto element_comp = game_object->get_transform()->find(element_type->get_type());

                                if (element_comp == nullptr) {
                                    continue;
                                }

                                static auto get_parent_method = sdk::get_object_method(game_object->get_transform(), "get_Parent");
                                auto parent = get_parent_method->call<::RETransform*>(context, game_object->get_transform());

                                if (parent != nullptr) {
                                    Vector4f offset{};

                                    std::optional<float> custom_ui_scale = std::nullopt;

                                    if (element_type == mhrise_speech_balloon_typedef) {
                                        static auto pos_data_field = mhrise_speech_balloon_typedef->get_field("posData");
                                        static auto npc_message_pos = pos_data_field->get_type()->get_field("NpcMessagePos");

                                        auto pos_data = pos_data_field->get_data<::REManagedObject*>(element_comp);

                                        if (pos_data != nullptr) {
                                            const auto y_offset = npc_message_pos->get_data<float>(pos_data);
                                            offset = Vector4f{0.0f, y_offset, 0.0f, 0.0f};
                                        } else {
                                            offset = Vector4f{0.0f, 1.0f, 0.0f, 0.0f};
                                        }
                                    } else if (element_type == mhrise_npc_head_message_typedef) {
                                        static auto pos_data_field = mhrise_npc_head_message_typedef->get_field("posData");
                                        static auto npc_message_pos = pos_data_field->get_type()->get_field("NpcMessagePos");
                                        
                                        auto pos_data = pos_data_field->get_data<::REManagedObject*>(element_comp);

                                        if (pos_data != nullptr) {
                                            const auto y_offset = npc_message_pos->get_data<float>(pos_data);
                                            offset = Vector4f{0.0f, y_offset, 0.0f, 0.0f};
                                        } else {
                                            offset = Vector4f{0.0f, 1.0f, 0.0f, 0.0f};
                                        }
                                    } else if (element_type == mhrise_head_message_typedef) {
                                        static auto message_pos_y_field = mhrise_head_message_typedef->get_field("MessagePosY");

                                        const auto y_offset = message_pos_y_field->get_data<float>(element_comp);
                                        offset = Vector4f{0.0f, y_offset, 0.0f, 0.0f};
                                    } else if (element_type == mhrise_otomo_head_message_typedef) { //airou and dog
                                        offset = Vector4f{0.0, 1.0f, 0.0f, 0.0f};
                                    } else if (element_type == kg_float_icon_behavior) {
                                        static auto param_field = kg_float_icon_behavior->get_field("_Param");
                                        static auto world_pos_field = param_field != nullptr ? param_field->get_type()->get_field("WorldPos") : nullptr;

                                        if (world_pos_field != nullptr) {
                                            auto param = param_field->get_data<::REManagedObject*>(element_comp);

                                            if (param != nullptr) {
                                                offset = world_pos_field->get_data<Vector4f>(param);
                                                custom_ui_scale = 5.0f;
                                            }
                                        }
                                    } else if (element_type == kg_general_vital_gauge_behavior) {
                                        static auto param_field = kg_general_vital_gauge_behavior->get_field("_OpenParam");
                                        static auto world_pos_field = param_field != nullptr ? param_field->get_type()->get_field("WorldPos") : nullptr;

                                        if (world_pos_field != nullptr) {
                                            auto param = param_field->get_data<::REManagedObject*>(element_comp);

                                            if (param != nullptr) {
                                                offset = world_pos_field->get_data<Vector4f>(param);
                                                custom_ui_scale = 5.0f;
                                            }
                                        }
                                    }

                                    fix_2d_position(sdk::get_transform_position(parent) + offset, true, custom_ui_scale);
                                } else {
                                    fix_2d_position(original_game_object_pos);
                                }
                            }
                        }

                        // ... RE7
                        if (gi.is_re7()) {
                            auto world_pos_attach_comp = game_object->get_transform()->find(ui_world_pos_attach_typedef->get_type());

                            // Fix the world position of the gui element
                            if (world_pos_attach_comp != nullptr) {
                                const auto& target_pos = *sdk::get_object_field<Vector4f>(world_pos_attach_comp, "_NowTargetPos");
                            
                                fix_2d_position(target_pos);
                            }
                        }
                    }
                }
            }
        }
    } else {
        spdlog::info("VR: on_pre_gui_draw_element: nullptr gameobject");
    }

    return true;
}

void VR::on_gui_draw_element(REComponent* gui_element, void* primitive_context) {
    //spdlog::info("VR: on_gui_draw_element");

    auto context = sdk::get_thread_context();

    // Restore elements back to original states
    for (auto& data : g_elements_to_reset) {
        sdk::call_object_func<void*>(data->view, "set_ViewType", context, data->view, (uint32_t)via::gui::ViewType::Screen);
        sdk::call_object_func<void*>(data->view, "set_Overlay", context, data->view, data->overlay);
        sdk::call_object_func<void*>(data->view, "set_Detonemap", context, data->view, data->detonemap);
        
        auto game_object = data->element->get_game_object();

        if (game_object != nullptr && game_object->get_transform() != nullptr) {
            //sdk::set_transform_position(game_object->get_transform(), data->original_position);

            auto& gui_matrix = game_object->get_transform()->get_world_transform();
            gui_matrix[3] = data->original_position;
        }
    }

    g_elements_to_reset.clear();
    inside_gui_draw = false;
}

void VR::on_pre_update_before_lock_scene(void* ctx) {
    /*auto camera = sdk::get_primary_camera();

    if (camera == nullptr) {
        return;
    }

    auto projection_matrix = get_current_projection_matrix(true);

    // Steps towards getting lens flares and volumetric lighting working
    // Get the FOV from the projection matrix
    const auto vfov = glm::degrees(2.0f * std::atan(1.0f / projection_matrix[1][1]));
    const auto aspect = projection_matrix[1][1] / projection_matrix[0][0];
    const auto hfov = vfov * aspect;
    
    spdlog::info("vFOV: {}", vfov);
    spdlog::info("Aspect: {}", aspect);

    sdk::call_object_func<void*>(camera, "set_FOV", sdk::get_thread_context(), camera, vfov);
    sdk::call_object_func<void*>(camera, "set_VerticalEnable", sdk::get_thread_context(), camera, true);
    sdk::call_object_func<void*>(camera, "set_AspectRatio", sdk::get_thread_context(), camera, aspect);*/
}

void VR::on_pre_lightshaft_draw(void* shaft, void* render_context) {
    m_in_lightshaft = true;

    /*static auto transparent_layer_t = sdk::find_type_definition("via.render.layer.Transparent");
    auto transparent_layer = sdk::renderer::find_layer(transparent_layer_t->type);

    spdlog::info("transparent layer: {:x}", (uintptr_t)transparent_layer);

    if (transparent_layer == nullptr) {
        return;
    }

    static auto scene_layer_t = sdk::find_type_definition("via.render.layer.Scene");
    auto scene_layer = transparent_layer->find_parent(scene_layer_t->type);

    spdlog::info("scene layer: {:x}", (uintptr_t)scene_layer);

    if (scene_layer == nullptr) {
        return;
    }

    scene_layer->update();

    spdlog::info("scene layer update: {:x}", (uintptr_t)(*(void***)scene_layer)[sdk::renderer::RenderLayer::UPDATE_VTABLE_INDEX]);*/
}

void VR::on_lightshaft_draw(void* shaft, void* render_context) {
    m_in_lightshaft = false;
}

thread_local bool timed_out = false;

void VR::on_pre_begin_rendering(void* entry) {
    auto runtime = get_runtime();

    if (!runtime->loaded) {
        return;
    }

    {
        // SF6VR lab: remember the game tick this render starts from; cap stereo pairs at the pace rate (left eyes)
        auto& lab = sf6lab::Lab::get();
        ++lab.renders;
        if (lab.g2_log.load() > 0) {
            static const auto base = (uintptr_t)utility::get_executable();
            auto g2 = *(uintptr_t*)(base + 0x118F0B60);
            if (g2 != 0) {
                spdlog::info("[SF6LAB] G2 frame {} tick {} +0x1d={} +0x170={:x} +0x178={:x} +0x180={:x}", m_frame_count + 1, lab.ticks.load(),
                    *(uint8_t*)(g2 + 0x1d), *(uintptr_t*)(g2 + 0x170), *(uintptr_t*)(g2 + 0x178), *(uintptr_t*)(g2 + 0x180));
            }
            --lab.g2_log;
        }
        lab.render_tick[(m_frame_count + 1) % lab.render_tick.size()] = lab.ticks.load();
        lab.tr('B', m_frame_count + 1, lab.ticks.load());
        if ((m_frame_count + 1) % 2 == m_left_eye_interval) {
            lab.cap_wait();
        }
    }

    m_in_render = true;

    // Use the gamepad/motion controller sticks to lerp the standing origin back to the center
    if (m_via_hid_gamepad.update()) {
        auto pad = sdk::call_native_func_easy<REManagedObject*>(m_via_hid_gamepad.object, m_via_hid_gamepad.t, "get_LastInputDevice");

        if (pad != nullptr) {
            // Move direction
            // It's not a Vector2f because via.vec2 is not actually 8 bytes, we don't want stack corruption to occur.
            const auto axis_l = (Vector2f)*pad->get_reflection_property<Vector3f*>("AxisL");
            const auto axis_r = (Vector2f)*pad->get_reflection_property<Vector3f*>("AxisR");

            // Lerp the standing origin back to HMD position
            // if the user is moving
            if (glm::length(axis_l) > 0.0f || glm::length(axis_r) > 0.0f) {
                const auto highest_length = std::max<float>(glm::length(axis_l), glm::length(axis_r));
                auto new_pos = get_position(vr::k_unTrackedDeviceIndex_Hmd);

                const auto delta = sdk::Application::get()->get_delta_time();

                new_pos.y = m_standing_origin.y;
                // Don't set the Y because it would look really strange
                m_standing_origin = glm::lerp(m_standing_origin, new_pos, ((float)highest_length * delta) * 0.01f);
            }
        }

        // TODO: do the same thing for the keyboard
        // will probably require some game-specific code
    }

    if (!inside_on_end && runtime->wants_reinitialize) {
        std::scoped_lock _{m_openvr_mtx};

        if (runtime->is_openvr()) {
            m_openvr->wants_reinitialize = false;
            reinitialize_openvr();
        } else if (runtime->is_openxr()) {
            m_openxr->wants_reinitialize = false;
            reinitialize_openxr();
        }
    }

    detect_controllers();

    //actual_frame_count = get_game_frame_count();
    m_frame_count++;
    actual_frame_count = m_frame_count;

    /*if (!inside_on_end) {
        spdlog::info("VR: frame count: {}", m_frame_count);
    } else {
        spdlog::info("VR: frame count: {} (inside on_end)", m_frame_count);
    }*/

    // if we timed out, just return. we're assuming that the rendering will go on as normal
    if (timed_out) {
        if (inside_on_end) {
            spdlog::warn("VR: on_pre_wait_rendering: timed out inside_on_end");
        } else {
            spdlog::warn("VR: on_pre_wait_rendering: timed out");
        }

        return;
    }

    if (runtime->needs_pose_update && inside_on_end) {
        spdlog::info("VR: on_pre_wait_rendering: inside on end!");
    }
    
    // Call WaitGetPoses
    if (!inside_on_end && m_frame_count % 2 == m_left_eye_interval) {
        runtime->consume_events(nullptr);
        update_hmd_state();
    }

    const auto should_update_camera = (m_frame_count % 2 == m_left_eye_interval) || is_using_afr();

    if (!inside_on_end && should_update_camera) {
        update_camera();
    } else if (inside_on_end) {
        update_camera_origin();
    }

    // update our internally stored render matrix
    update_render_matrix();
    //fix_temporal_effects(); // BAD way to do it!
}

void VR::on_begin_rendering(void* entry) {
    //spdlog::info("BeginRendering");
    sf6vr::Smooth::get().on_begin_rendering_post(); // SF6VR build 8: both eyes draw this tick's animated meshes
}

void VR::on_pre_end_rendering(void* entry) {
    auto runtime = get_runtime();

    if (!runtime->loaded) {
        return;
    }

    if (runtime->ready() && m_frame_count % 2 == m_left_eye_interval) {
        const auto stage = runtime->get_synchronize_stage();

        if (stage == VRRuntime::SynchronizeStage::LATE && runtime->synchronize_frame() == VRRuntime::Error::SUCCESS) {
            if (runtime->is_openxr()) {
                m_openxr->begin_frame();
            }
        }
    }
}

void VR::on_end_rendering(void* entry) {
    // we set this because we've enabled asynchronous rendering
    // by the time the next frame (right eye) starts,
    // the frame count might get modified, screwing up our logic
    // so we need a render frame count to compare against
    m_render_frame_count = m_frame_count;

    auto runtime = get_runtime();

    if (!runtime->loaded) {
        return;
    }

    // TODO: Check later if this is even necessary
    if ((!runtime->ready()) && !inside_on_end) {
        restore_camera();

        inside_on_end = false;
        m_in_render = false;
        return;
    }

    if (is_using_afr() || inside_on_end) {
        if (is_using_afr()) {
            restore_camera();
            m_in_render = false;
        }

        return;
    }

    // Only render again on even (left eye) frames
    // We're checking == 1 because at this point, the frame has finished.
    // Meaning the previous frame was a left eye frame.
    if (!inside_on_end && m_render_frame_count % 2 == m_left_eye_interval) {
        inside_on_end = true;
        
        // Try to render again for the right eye
        auto app = sdk::Application::get();

        static auto app_type = sdk::find_type_definition("via.Application");
        static auto set_max_delta_time_fn = app_type->get_method("set_MaxDeltaTime");

        // RE8 and onwards...
        // defaults to 2, and will slow the game down if frame rate is too low
        if (set_max_delta_time_fn != nullptr) {
            // static func, no need for app
            set_max_delta_time_fn->call<void*>(sdk::get_thread_context(), 10.0f);
        }

        static auto chain = app->generate_chain("WaitRendering", "EndRendering");
        static bool do_once = true;

        if (do_once) {
            do_once = false;

            // Remove these from the chain (std::vector)
            auto entries_to_remove = std::vector<std::string> {
                "WaitRendering",
                "UpdatePhysicsCharacterController",
                "UpdateTelemetry",
                "UpdateMovie", // Causes movies to play twice as fast if ran again
                "UpdateSpeedTree",
                "UpdateHansoft",
                "UpdatePuppet",
                // The dynamics stuff causes a cloth physics step in the right eye
                "BeginRenderingDynamics",
                "BeginDynamics",
                "EndRenderingDynamics",
                "EndDynamics",
                "EndPhysics",
                "RenderDynamics",
                "DevelopRenderer",
                "DrawWidget"
            };

            for (auto& entry : entries_to_remove) {
                chain.erase(std::remove_if(chain.begin(), chain.end(), [&](auto& func) {
                    return entry == func->get_description();
                }), chain.end());
            }

            {
                auto all = app->generate_chain("UpdateBehavior", "EndRendering");
                std::string an{};
                for (auto& func : all) { an += std::string{func->get_description()} + ", "; }
                spdlog::info("[SF6VR] RIGHTEYE whole tick ({} steps): {}", all.size(), an);
            }
            {
                std::string names{};
                for (auto& func : chain) { names += std::string{func->get_description()} + ", "; }
                spdlog::info("[SF6VR] RIGHTEYE chain ({} steps): {}", chain.size(), names);
            }
            if (sdk::GameIdentity::get().tdb_ver() < 73) {
                chain.erase(std::remove_if(chain.begin(), chain.end(), [](auto& func) {
                    return func->get_description() == std::string_view{"RenderLandscape"};
                }), chain.end());
            }
        }

        sdk::renderer::wait_rendering();
        sdk::renderer::begin_update_primitive();

        //static auto update_geometry = app->get_function("UpdateGeometry");
        static auto begin_update_effect = app->get_function("BeginUpdateEffect");
        static auto update_effect = app->get_function("UpdateEffect");
        static auto end_update_effect = app->get_function("EndUpdateEffect");
        static auto prerender_gui = app->get_function("PrerenderGUI");
        static auto begin_update_primitive = app->get_function("BeginUpdatePrimitive");

        // SO. Let me explain what's happening here.
        // If we try and just render a frame in this naive way in this order:
        // BeginUpdatePrimitive,
        // WaitRendering,
        // BeginRendering,
        // UpdatePrimitive,
        // EndPrimitive,
        // EndRendering,
        // This will end up having a chance to crash when rendering fluid effects for some reason when calling UpdatePrimitive.
        // The crash happens because some pipeline state inside the fluid simulator gets set to null.
        // So, we manually call BeginEffect, and then EndUpdateEffect
        // Which somehow solves the crash.
        // We don't call UpdateEffect because it will make effects appear to run at a higher framerate
        if (begin_update_effect != nullptr) {
            begin_update_effect->func(begin_update_effect->entry);
        }

        /*if (update_effect != nullptr) {
            update_effect->func(update_effect->entry);
        }*/

        if (end_update_effect != nullptr) {
            end_update_effect->func(end_update_effect->entry);
        }

        if (prerender_gui != nullptr) {
            prerender_gui->func(prerender_gui->entry);
        }

        // SF6VR lab: "chainpre <name>" runs an engine step once more right before the right eye's pass
        sf6vr::Smooth::get().before_second_eye(); // lab: redirty
        sf6vr::Smooth::get().before_right_eye();  // joint palette parity
        // SF6VR lab: find the renderer's frame counter (the value get_RenderFrame returns) and, with "rfdec 1", step it back by
        // one before the right eye so its BeginRendering lands on the same frame slot as the left eye's.
        {
            auto& lab = sf6lab::Lab::get();
            static std::vector<size_t> s_cand{};
            static bool s_scanned = false;
            static int s_rounds = 0;
            auto r = sdk::renderer::get_renderer();
            const auto rf = r != nullptr ? r->get_render_frame() : std::nullopt;
            if (rf.has_value()) {
                auto base = (uint32_t*)r;
                if (!s_scanned) {
                    for (size_t i = 0; i < 0x4000 / 4; ++i) { if (base[i] == *rf) s_cand.push_back(i * 4); }
                    s_scanned = true;
                } else if (s_rounds < 20) {
                    std::erase_if(s_cand, [&](size_t o) { return *(uint32_t*)((uintptr_t)r + o) != *rf; });
                    if (++s_rounds == 20) {
                        std::string os{};
                        for (auto o : s_cand) { os += fmt::format("0x{:x} ", o); }
                        spdlog::info("[SF6LAB] RENDERFRAME {} offsets holding get_RenderFrame ({}): {}", s_cand.size(), *rf, os);
                    }
                }
                if (lab.rf_dec.load() && s_rounds >= 20 && !s_cand.empty()) {
                    for (auto o : s_cand) { *(uint32_t*)((uintptr_t)r + o) += (lab.rf_mode.load() == 2 ? 1u : (uint32_t)-1); }
                }
            }
        }
        const auto pre_list = sf6lab::Lab::get().chain_pre_list();
        // SF6VR lab: "layerupd 1|2": run RenderLayer::update() on every via.render.layer.Scene layer before the right eye's
        // pass (1) or right after its BeginRendering (2) (Fable 2026-11-28, FABLE_SCENE_BUFFER.md)
        const int layer_upd = sf6lab::Lab::get().layer_upd.load();
        auto run_layer_update = [&]() {
            auto root = sdk::renderer::get_root_layer();
            if (root == nullptr) return;
            if (sf6lab::Lab::get().layer_all.load()) {
                // every layer under the root, depth first (Fable step 7)
                std::function<void(sdk::renderer::RenderLayer*, int)> walk = [&](sdk::renderer::RenderLayer* l, int d) {
                    if (l == nullptr || d > 8) return;
                    if (l != root) l->update();
                    auto& kids = l->get_layers();
                    for (auto k : kids) walk(k, d + 1);
                };
                walk(root, 0);
                return;
            }
            for (auto l : root->find_all_scene_layers()) {
                if (l != nullptr) l->update();
            }
        };
        if (layer_upd == 1) {
            run_layer_update();
        }
        // SF6VR lab: "jobdump" (read only): log the job structs of via.render.EntityRenderer and the renderer's known job, each qword
        // shown as exe+RVA when it points into the exe, so the job functions registered by the protected constructor can be located.
        if (sf6lab::Lab::get().job_dump.exchange(false)) {
            const auto base = (uintptr_t)utility::get_executable();
            const auto dos = (IMAGE_DOS_HEADER*)base;
            const auto nt = (IMAGE_NT_HEADERS64*)(base + dos->e_lfanew);
            const auto size = (uintptr_t)nt->OptionalHeader.SizeOfImage;
            auto fmt_q = [&](uintptr_t v) {
                if (v >= base && v < base + size) return fmt::format("exe+{:x}", v - base);
                return fmt::format("{:x}", v);
            };
            auto dump = [&](const char* what, uintptr_t p, size_t bytes) {
                std::string line{};
                for (size_t o = 0; o < bytes; o += 8) {
                    line += fmt::format("+{:x}={} ", o, fmt_q(*(uintptr_t*)(p + o)));
                }
                spdlog::info("[SF6LAB] JOBDUMP {} at {:x}: {}", what, p, line);
            };
            auto R = *(uintptr_t*)(base + 0x118F0B98);
            auto ER = *(uintptr_t*)(base + 0x118F0B08);
            spdlog::info("[SF6LAB] JOBDUMP exe base {:x} size {:x}, renderer {:x}, EntityRenderer {:x}", base, size, R, ER);
            if (R != 0) dump("renderer job +0x37f0 (known fn exe+8361d50)", R + 0x37f0, 0xc0);
            if (ER != 0) {
                for (uintptr_t o : {0xf0, 0x2b0, 0x9b0, 0xb70, 0xd30}) {
                    dump(fmt::format("EntityRenderer job +0x{:x}", o).c_str(), ER + o, 0xc0);
                }
                dump("EntityRenderer vtable area +0x0", ER, 0x80);
                // meshes in ER+0xd50 (count ER+0xd58): vtable and its +0x60/+0x68/+0xa0 functions, grouped
                auto arr = *(uintptr_t**)(ER + 0xd50);
                const auto cnt = *(uint32_t*)(ER + 0xd58);
                std::map<uintptr_t, int> vts{};
                std::map<uintptr_t, uintptr_t> sample{};
                for (uint32_t i = 0; arr != nullptr && i < cnt && i < 20000; ++i) {
                    auto m = arr[i];
                    if (m == 0) continue;
                    auto vt = *(uintptr_t*)m;
                    ++vts[vt];
                    sample.emplace(vt, m);
                }
                spdlog::info("[SF6LAB] JOBDUMP meshes {} in ER+0xd50, {} vtables", cnt, vts.size());
                for (auto& [vt, n] : vts) {
                    spdlog::info("[SF6LAB] JOBDUMP mesh vtable {} x{} (sample {:x}): +60={} +68={} +a0={}", fmt_q(vt), n, sample[vt],
                        fmt_q(*(uintptr_t*)(vt + 0x60)), fmt_q(*(uintptr_t*)(vt + 0x68)), fmt_q(*(uintptr_t*)(vt + 0xa0)));
                }
            }
        }
        // SF6VR lab: Fable bisection list (FABLE_SCENE_BUFFER.md, second pass). Game functions by RVA (base 0x140000000 on 1.0.0.34).
        if (const int b = sf6lab::Lab::get().bisect.load(); b != 0) {
            static const auto base = (uintptr_t)utility::get_executable();
            auto G = [&](uintptr_t va) { return *(void**)(base + (va - 0x140000000)); };
            using F1 = void (*)(void*);
            auto call1 = [&](uintptr_t fva, void* a) { ((F1)(base + (fva - 0x140000000)))(a); };
            using Kick = void (*)(void*, void*, int, int);
            using Wait = void (*)(void*, void*);
            auto JS = G(0x1518f0a78);
            auto ER = G(0x1518f0b08);
            if (b == 8 && JS != nullptr) {
                // Opus test 3: an extra BeginRendering, then what EndRendering does first: wait for the job at [R+0x3b90], clear it
                auto R = (uint8_t*)G(0x1518f0b98);
                if (auto f = app->get_function("BeginRendering"); f != nullptr && R != nullptr) {
                    f->func(f->entry);
                    auto h = *(void**)(R + 0x3b90);
                    if (h != nullptr) {
                        ((Wait)(base + (0x146f518c0 - 0x140000000)))(JS, h);
                        *(void**)(R + 0x3b90) = nullptr;
                    }
                }
            } else if (b == 2 && ER != nullptr && JS != nullptr) {
                call1(0x14847db70, ER);
                ((Wait)(base + (0x146f518c0 - 0x140000000)))(JS, (uint8_t*)ER + 0x9b0);
            } else if (b == 3) {
                const std::pair<uintptr_t, uintptr_t> calls[] = {
                    {0x14830e5e0, 0x1518f0bd8}, {0x1482dc610, 0x1518f0b18}, {0x14856b110, 0x151c60d38}, {0x1483549a0, 0x1518f0ba8},
                    {0x1483d6110, 0x1518f0b48}, {0x1484010c0, 0x1518f0b30}, {0x148492c10, 0x1518f0ae8}, {0x14847bfb0, 0x1518f0b08},
                    {0x14847edc0, 0x1518f0b00}};
                const int mask = sf6lab::Lab::get().bisect_mask.load();
                for (int i = 0; i < 9; ++i) {
                    if ((mask >> i) & 1) {
                        if (auto a = G(calls[i].second); a != nullptr) call1(calls[i].first, a);
                    }
                }
            }
        }
        // SF6VR lab (Fable lead b): singleton G2 (pointer at exe+0x118F0B60); BeginRendering picks buffer +0x180 = (+0x1d ? +0x178 : +0x170).
        // "g2flip 1": flip +0x1d for the right eye's pass, put it back after.
        uint8_t* g2_flag = nullptr;
        uint8_t g2_old = 0;
        if (sf6lab::Lab::get().g2_flip.load()) {
            static const auto base = (uintptr_t)utility::get_executable();
            auto g2 = *(uintptr_t*)(base + 0x118F0B60);
            if (g2 != 0) {
                g2_flag = (uint8_t*)(g2 + 0x1d);
                g2_old = *g2_flag;
                *g2_flag = g2_old ? 0 : 1;
            }
        }
        auto run_pre = [&]() {
            for (const auto& n : pre_list) {
                if (!n.empty() && n[0] == '!') { // "!Name": the game's own function, no REFramework callbacks
                    auto f = app->get_function(n.substr(1));
                    auto orig = Hooks::get()->get_original_entry(n.substr(1));
                    if (f != nullptr && orig != nullptr) {
                        orig(f->entry);
                    }
                    continue;
                }
                if (auto f = app->get_function(n); f != nullptr) {
                    f->func(f->entry);
                }
            }
        };
        const bool pre_after_begin = sf6lab::Lab::get().chain_pre_after_begin.load();
        if (!pre_after_begin) {
            run_pre();
        }
        for (auto func : chain) {
            //spdlog::info("Calling {}", func->description);
            if (std::string_view{func->get_description()} == "RenderGUI") {
                sf6vr::Smooth::get().after_right_begin();
            }
            if (layer_upd == 2 && std::string_view{func->get_description()} == "RenderGUI") {
                run_layer_update();
            }
            if (pre_after_begin && std::string_view{func->get_description()} == "RenderGUI") {
                run_pre(); // right after BeginRendering
            }
            // SF6VR lab: "chainskip <name>" leaves a step out of the right eye's pass (find what moves the fighters)
            if (sf6lab::Lab::get().chain_skipped(func->get_description())) {
                continue;
            }
            func->func(func->entry);
        }

        if (g2_flag != nullptr) {
            *g2_flag = g2_old;
        }

        restore_camera();

        m_in_render = false;
        inside_on_end = false;

        // SF6VR lab: tick pacing. One more stereo pair from the same game tick when the pacing credit says so.
        // The left eye of the extra pair runs the same render pass with inside_on_end off, so it gets a fresh head
        // pose and xrWaitFrame like any left eye; its own EndRendering then renders the right eye above (nested).
        auto& lab = sf6lab::Lab::get();

        static bool s_in_extra_pair = false; // the extra pair's own right eye comes back through here: no accounting

        if (!s_in_extra_pair) {
            lab.after_normal_pair();
        }

        if (!s_in_extra_pair && lab.want_extra_pair()) {
            ++lab.extra_pairs;
            s_in_extra_pair = true;

            sdk::renderer::wait_rendering();
            sdk::renderer::begin_update_primitive();

            if (begin_update_effect != nullptr) {
                begin_update_effect->func(begin_update_effect->entry);
            }

            if (end_update_effect != nullptr) {
                end_update_effect->func(end_update_effect->entry);
            }

            if (prerender_gui != nullptr) {
                prerender_gui->func(prerender_gui->entry);
            }

            for (auto func : chain) {
                func->func(func->entry);
            }

            restore_camera();
            m_in_render = false;
            inside_on_end = false;
            s_in_extra_pair = false;
        }
    }
}

void VR::on_pre_wait_rendering(void* entry) {
}

void VR::on_wait_rendering(void* entry) {
    if (!get_runtime()->loaded) {
        return;
    }

    timed_out = false;

    if (!is_hmd_active()) {
        return;
    }

    // wait for m_present_finished (std::condition_variable)
    // to be signaled
    // only on the left eye interval because we need the right eye
    // to start render work as soon as possible
    if (((m_frame_count + 1) % 2) == m_left_eye_interval) {
        if (WaitForSingleObject(m_present_finished_event, 333) == WAIT_TIMEOUT) {
            timed_out = true;
        }

        ResetEvent(m_present_finished_event);
    }
}

// SF6VR mod menu: setup once, poll input every game tick, one automatic recenter at start
static std::unique_ptr<FunctionHook> g_sf6vr_xinput_hook{};

void VR::sf6vr_menu_tick() {
    auto& menu = sf6vr::Menu::get();
    static bool s_setup = false;
    if (!s_setup) {
        s_setup = true;
        menu.init();
        menu.resolution_now = (int)std::lround(m_resolution_scale->value() * 100.0f);
        menu.s.resolution_pct = menu.resolution_now; // Resolution lives in REFramework's own setting
        menu.get_head = [this]() {
            sf6vr::Pose p{};
            const auto& l = m_openxr->view_space_location.pose;
            p.px = l.position.x; p.py = l.position.y; p.pz = l.position.z;
            p.qx = l.orientation.x; p.qy = l.orientation.y; p.qz = l.orientation.z; p.qw = l.orientation.w;
            if (const auto lab_yaw = sf6lab::Lab::get().head_yaw.load(); lab_yaw != 0.0f) { // lab: fake head turn also turns the anchors
                const auto q = glm::quat{p.qw, p.qx, p.qy, p.qz} * glm::angleAxis(glm::radians(lab_yaw), glm::vec3{0.0f, 1.0f, 0.0f});
                p.qx = q.x; p.qy = q.y; p.qz = q.z; p.qw = q.w;
            }
            return p;
        };
        menu.do_recenter = [this]() {
            // v1.0.1: also the head's position and height (Steve's Quest 3 test: the first run's start point was taken before
            // Virtual Desktop's tracking settled, the room sat in the floor and Recenter, yaw only, could not fix it)
            recenter_view();
            const auto before = get_standing_origin();
            set_standing_origin(get_position(0));
            const auto after = get_standing_origin();
            spdlog::info("[SF6VR] RECENTER head start point ({:.2f}, {:.2f}, {:.2f}) -> ({:.2f}, {:.2f}, {:.2f})", before.x, before.y, before.z,
                after.x, after.y, after.z);
        };
        menu.take_snapshot = []() { sf6lab::Lab::get().request_snapshot("menu"); };
        menu.apply_resolution = [this](int pct) {
            m_resolution_scale->value() = (float)pct / 100.0f;
            g_framework->request_save_config();
            spdlog::info("[SF6VR] RESOLUTION next launch {}% (now {}%)", pct, sf6vr::Menu::get().resolution_now);
        };

        for (auto dll : {L"xinput1_4.dll", L"xinput1_3.dll", L"xinput9_1_0.dll"}) {
            if (auto mod = GetModuleHandleW(dll); mod != nullptr) {
                if (auto fn = GetProcAddress(mod, "XInputGetState"); fn != nullptr) {
                    g_sf6vr_xinput_hook = std::make_unique<FunctionHook>((uintptr_t)fn, (uintptr_t)&sf6vr::xinput_get_state_hook);
                    if (g_sf6vr_xinput_hook->create()) {
                        menu.xinput_original = (sf6vr::Menu::XInputGetStateFn)g_sf6vr_xinput_hook->get_original();
                        spdlog::info("[SF6VR] MENU hooked XInputGetState in {}: the game gets an idle pad while the menu is open", utility::narrow(dll));
                    } else {
                        menu.xinput_original = (sf6vr::Menu::XInputGetStateFn)fn;
                        spdlog::warn("[SF6VR] MENU could not hook XInputGetState in {}: menu presses also reach the game", utility::narrow(dll));
                    }
                    break;
                }
            }
        }
        if (menu.xinput_original == nullptr) {
            if (auto mod = LoadLibraryW(L"xinput1_4.dll"); mod != nullptr) {
                menu.xinput_original = (sf6vr::Menu::XInputGetStateFn)GetProcAddress(mod, "XInputGetState");
            }
            spdlog::warn("[SF6VR] MENU the game has no XInput loaded; the menu reads the pad itself, the game is not blocked");
        }
        DInputHook::s_block_keys = []() { return sf6vr::Menu::get().block_input.load(); };
    }

    menu.poll();

    // SF6VR: each eye's field of view and offset once VR runs (for the "picture off to the right and down" report, build 3)
    {
        static bool s_fov_logged = false;
        if (!s_fov_logged && m_openxr->ready() && m_openxr->stage_views.size() >= 2 && m_openxr->views.size() >= 2) {
            s_fov_logged = true;
            for (int i = 0; i < 2; ++i) {
                const auto& f = m_openxr->views[i].fov;
                const auto& p = m_openxr->views[i].pose.position;
                spdlog::info("[SF6VR] EYEVIEW {} fov left {:.2f} right {:.2f} up {:.2f} down {:.2f} deg, offset ({:.4f}, {:.4f}, {:.4f}) m",
                    i == 0 ? "left" : "right", f.angleLeft * 57.2958f, f.angleRight * 57.2958f, f.angleUp * 57.2958f, f.angleDown * 57.2958f, p.x, p.y, p.z);
            }
        }
    }

    // SF6VR: the game drew its picture at its own size (config.ini was read before the mod wrote the eye size): it then sits small
    // in a corner of each eye. Tell the player once to restart (the next start reads the eye size the mod saved).
    {
        extern std::atomic<uint32_t> g_sf6vr_game_asked_w;
        extern std::atomic<uint32_t> g_sf6vr_game_asked_h;
        static bool s_told = false;
        const auto aw = g_sf6vr_game_asked_w.load(), ah = g_sf6vr_game_asked_h.load();
        if (!s_told && aw > 0 && ah > 0 && is_hmd_active() && (std::abs((int)aw - (int)get_hmd_width()) > 50 || std::abs((int)ah - (int)get_hmd_height()) > 50)) {
            s_told = true;
            menu.notice = "The game's picture size changed (new Resolution or first start). It is stretched to fit for now: restart the game once for full sharpness.";
            menu.set_open(true, "the game's picture size is wrong: restart notice");
            spdlog::warn("[SF6VR] EYESIZE the game draws a {}x{} picture, the eyes are {}x{}: the menu asks the player to restart the game once",
                aw, ah, get_hmd_width(), get_hmd_height());
        }
    }

    // one automatic recenter, 3 s after the session is focused (standards "Automatic recenter at start")
    static std::chrono::steady_clock::time_point s_focused_since{};
    static bool s_auto_done = false;
    if (!s_auto_done && m_openxr->ready() && m_openxr->session_state == XR_SESSION_STATE_FOCUSED) {
        if (s_focused_since.time_since_epoch().count() == 0) {
            s_focused_since = std::chrono::steady_clock::now();
        } else if (std::chrono::steady_clock::now() - s_focused_since > std::chrono::seconds(3)) {
            s_auto_done = true;
            menu.recenter("automatic, 3 s after VR started");
        }
    }
}

void VR::on_frame() {
    if (get_runtime()->loaded && is_hmd_active()) {
        sf6vr::Menu::get().draw();
        return;
    }

    // SF6VR build 16 (standards "OpenXR start failures"): a flat game must never be silent. When VR did not start, say so on the
    // monitor with the error and one plain step. RigB saw "Could not create openxr instance: -2" twice when SteamVR's server was
    // not running yet; a restart of the game fixed it.
    std::string err{};
    if (m_openxr != nullptr && m_openxr->error.has_value()) {
        err = m_openxr->error.value();
    }
    if (err.empty()) {
        return;
    }
    static bool s_logged = false;
    if (!s_logged) {
        s_logged = true;
        spdlog::error("[SF6VR] VR DID NOT START: {} (the notice is shown on the monitor)", err);
    }
    ImGui::SetNextWindowPos(ImVec2{40.0f, 160.0f}, ImGuiCond_Always); // below REFramework's own small window
    ImGui::SetNextWindowSize(ImVec2{760.0f, 0.0f}, ImGuiCond_Always);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4{0.06f, 0.05f, 0.14f, 0.95f});
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4{1.0f, 0.18f, 0.6f, 1.0f});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 2.0f);
    ImGui::Begin("##sf6vr_notstarted", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav);
    if (sf6vr_font::g_menu_font_bold != nullptr) ImGui::PushFont(sf6vr_font::g_menu_font_bold);
    ImGui::TextColored(ImVec4{1.0f, 0.4f, 0.75f, 1.0f}, "STREET FIGHTER 6 VR: VR DID NOT START");
    if (sf6vr_font::g_menu_font_bold != nullptr) ImGui::PopFont();
    if (sf6vr_font::g_menu_font != nullptr) ImGui::PushFont(sf6vr_font::g_menu_font);
    ImGui::PushTextWrapPos(740.0f);
    ImGui::TextWrapped("Turn on your headset and start SteamVR (Pimax) or Virtual Desktop (Quest) first, wait until it is ready, then close the game and start it again.");
    ImGui::TextDisabled("Error: %s", err.c_str());
    ImGui::TextDisabled("Details are in re2_framework_log.txt in the game folder.");
    ImGui::PopTextWrapPos();
    if (sf6vr_font::g_menu_font != nullptr) ImGui::PopFont();
    ImGui::End();
    ImGui::PopStyleVar(1);
    ImGui::PopStyleColor(2);
}

void VR::on_pre_application_entry(void* entry, const char* name, size_t hash) {
    // SF6VR: the online block is installed whether or not VR starts (offline single player only)
    if (hash == "UpdateBehavior"_fnv) {
        sf6vr::Online::get().install(); // once
    }

    if (!get_runtime()->loaded) {
        return;
    }

    // SF6VR build 24: in VR SF6's via.Application Active stays false (flat it turns true once the window is in front; RigB
    // 2026-12-03), and SF6 then ignores the keyboard although its keyboard device sees the keys (World Tour name box, menus).
    // Keep it on before the input and game updates while VR runs and the game window is in front, so Alt+Tab still stops keys.
    if ((hash == "UpdateHID"_fnv || hash == "UpdateBehavior"_fnv) && sf6vr::keys::keep_active.load() && get_runtime()->ready()) {
        static const auto app_t = sdk::find_type_definition("via.Application");
        static const auto get_active = app_t != nullptr ? app_t->get_method("get_Active") : nullptr;
        static const auto set_active = app_t != nullptr ? app_t->get_method("set_Active") : nullptr;
        const auto wnd = g_framework->get_window();
        if (get_active != nullptr && set_active != nullptr && wnd != nullptr && GetForegroundWindow() == wnd) {
            auto ctx = sdk::get_thread_context();
            if (!get_active->call<bool>(ctx)) {
                set_active->call<void*>(ctx, true);
                static uint64_t s_count = 0;
                if (s_count++ == 0) {
                    spdlog::info("[SF6VR] ACTIVE via.Application Active was off in VR with the game window in front: kept on so the keyboard reaches the game");
                }
            }
        } else if (get_active == nullptr || set_active == nullptr) {
            static bool s_warned = false;
            if (!s_warned) {
                s_warned = true;
                spdlog::warn("[SF6VR] ACTIVE via.Application get_Active/set_Active not found: keyboard in VR not fixed");
            }
        }
    }

    switch (hash) {
        case "UpdateBehavior"_fnv: {
            // SF6VR lab: one game tick
            auto& lab = sf6lab::Lab::get();
            // smooth motion (option 2): in a fight, tick at the headset rate and hold the fight update 1 tick in 6 (72 Hz)
            {
                auto& sm = sf6vr::Smooth::get();
                sm.install();
                sm.tick = lab.ticks.load() + 1; // this tick's number (on_tick below counts it)
                if (lab.cam_info.exchange(false)) {
                    // lab: every camera in the scene, its FOV and whether it is the primary one (black main menu hunt)
                    auto ctx = sdk::get_thread_context();
                    auto scene = sdk::get_current_scene();
                    static auto scene_t = sdk::find_type_definition("via.Scene");
                    static auto cam_t = sdk::find_type_definition("via.Camera");
                    static auto comp_t = sdk::find_type_definition("via.Component");
                    static auto go_t = sdk::find_type_definition("via.GameObject");
                    if (scene != nullptr && cam_t != nullptr) {
                        auto arr = scene_t->get_method("findComponents(System.Type)")->call<sdk::SystemArray*>(ctx, scene, cam_t->get_runtime_type());
                        const auto prim = sdk::get_primary_camera();
                        for (auto c : *arr) {
                            if (c == nullptr) continue;
                            auto go = comp_t->get_method("get_GameObject")->call<::REGameObject*>(ctx, c);
                            auto ns = go != nullptr ? go_t->get_method("get_Name")->call<::SystemString*>(ctx, go) : nullptr;
                            const float fov = cam_t->get_method("get_FOV")->call<float>(ctx, c);
                            const auto pos = sdk::get_transform_position(go->get_transform());
                            spdlog::info("[SF6LAB] CAM {} fov {:.2f} pos ({:.2f},{:.2f},{:.2f}){}", ns ? utility::re_string::get_string(ns) : "?", fov, pos.x, pos.y, pos.z,
                                (void*)c == (void*)prim ? " PRIMARY" : "");
                        }
                        if (auto root = sdk::renderer::get_root_layer(); root != nullptr) {
                            for (auto l : root->find_all_scene_layers()) {
                                if (l == nullptr) continue;
                                auto cam = l->get_camera();
                                std::string cn = "none";
                                if (cam != nullptr) {
                                    auto go = comp_t->get_method("get_GameObject")->call<::REGameObject*>(ctx, cam);
                                    auto ns = go != nullptr ? go_t->get_method("get_Name")->call<::SystemString*>(ctx, go) : nullptr;
                                    cn = ns ? utility::re_string::get_string(ns) : "?";
                                }
                                spdlog::info("[SF6LAB] SCENELAYER view {} enabled {} mirror {} camera {}{}", l->get_view_id(), l->is_enabled(),
                                    l->get_mirror() != nullptr, cn, l->is_fully_rendered() ? " (fully rendered)" : "");
                            }
                        }
                    }
                }
                if (const int c = lab.cmd_eyefix.exchange(-1); c >= 0) { sm.eye_fix = c; spdlog::info("[SF6LAB] eyefix {}", c); }
                if (const int c = lab.cmd_eyelog.exchange(-1); c >= 0) { sm.eye_log = c; }
                if (const int c = lab.cmd_meshdiff.exchange(-1); c >= 0) { sm.mesh_diff = c; }
                if (const int c = lab.cmd_syncx.exchange(-1); c >= 0) { sm.sync_extra = c; }
                if (const int c = lab.cmd_menu.exchange(-1); c >= 0) { sf6vr::Menu::get().set_open(c == 1, "lab command"); }
                if (const int c = lab.cmd_alphatest.exchange(-99); c != -99) { sm.alpha_test = c; }
                if (const int c = lab.cmd_menunav.exchange(-1); c >= 0) { sf6vr::Menu::get().lab_nav(c); }
                sm.on_tick_start();
                if (const int c = lab.cmd_altlift.exchange(-1); c >= 0) { sm.alt_lift = (c != 0); sm.alt_root = (c == 2 || c == 4 || c == 5); sm.alt_mod3 = (c == 3 || c == 4); sm.alt_ramp = (c == 5); }
                if (const int c = lab.cmd_redirty.exchange(-1); c >= 0) { sm.redirty = c; }
                if (const int c = lab.cmd_smooth.exchange(-1); c >= 0) { sm.enabled = (c != 0); }
                if (const int c = lab.cmd_fill.exchange(-1); c >= 0) { sm.fill_held = (c != 0); }
                if (const int c = lab.cmd_smode.exchange(-1); c >= 0) { sm.mode = c; }
                const bool want = sm.enabled.load() && !lab.lab_override.load() && sm.fight_running() && lab.headset_hz > 60.5f && lab.headset_hz <= lab.smooth_max_hz.load() + 0.5f;
                if (want != sm.active.load()) {
                    spdlog::info("[SF6VR] SMOOTH {} ({})", want ? "on: game ticks at the headset rate, fight held to 60 frames a second" : "off: 60 ticks a second plus extra stereo pairs",
                        sm.fight_running() ? "fight running" : "no fight");
                    sm.active = want;
                }
                lab.smooth_mode = want;
                // v1.0.2: World Tour pacing (SF6Lab follow_headset). A fight = app.BattleFlow.Update seen in the last 300 ms
                // (Fighting Ground and World Tour street fights alike).
                if (const int c = lab.cmd_worldpace.exchange(-1); c >= 0) { sf6vr::Menu::get().s.world_pacing = c != 0 ? 1 : 0; }
                if (const int c = lab.cmd_wt30.exchange(-1); c >= 0) { sf6vr::Menu::get().s.wt_battle_limit = c != 0 ? 1 : 0; }
                if (const int c = lab.cmd_catchup.exchange(-1); c >= 0) { sf6vr::Menu::get().s.fight_catchup = c != 0 ? 1 : 0; }
                sm.catchup = sf6vr::Menu::get().s.fight_catchup == 1; // build 25: World Tour fights below 60 ticks keep full speed
                // build 25 (not verified): the game's light shafts (via.render.LightShaft, screen-space sun rays) hidden in VR.
                // Steve's gym snapshots (RigA 2026-12-04) show a big glare from the windows that differs between the eyes and
                // flickers. Setting light_shafts (sf6vr.ini, 0 hide = default), lab "lightshaft 0|1". Checked every 2 s.
                if (const int c = lab.cmd_lightshaft.exchange(-1); c >= 0) { sf6vr::Menu::get().s.light_shafts = c != 0 ? 1 : 0; }
                {
                    static auto s_next = std::chrono::steady_clock::now();
                    static std::unordered_set<void*> s_hidden{};
                    static int s_last_found = -1, s_last_changed = -1;
                    const auto now = std::chrono::steady_clock::now();
                    if (now >= s_next) {
                        s_next = now + std::chrono::seconds(2);
                        const bool hide = sf6vr::Menu::get().s.light_shafts == 0 && is_hmd_active();
                        static auto scene_t = sdk::find_type_definition("via.Scene");
                        static auto ls_t = sdk::find_type_definition("via.render.LightShaft");
                        static auto find_m = scene_t != nullptr ? scene_t->get_method("findComponents(System.Type)") : nullptr;
                        static auto get_en = ls_t != nullptr ? ls_t->get_method("get_Enabled") : nullptr;
                        static auto set_en = ls_t != nullptr ? ls_t->get_method("set_Enabled") : nullptr;
                        static bool s_warned = false;
                        auto scene = sdk::get_current_scene();
                        if (ls_t == nullptr || find_m == nullptr || get_en == nullptr || set_en == nullptr) {
                            if (!s_warned) {
                                s_warned = true;
                                spdlog::warn("[SF6VR] LIGHTSHAFT via.render.LightShaft or its Enabled property not found: light shafts left as they are");
                            }
                        } else if (scene != nullptr && (hide || !s_hidden.empty())) {
                            auto ctx = sdk::get_thread_context();
                            auto arr = find_m->call<sdk::SystemArray*>(ctx, scene, ls_t->get_runtime_type());
                            int found = 0, changed = 0;
                            if (arr != nullptr) {
                                for (auto c : *arr) {
                                    if (c == nullptr) continue;
                                    ++found;
                                    const bool on = get_en->call<bool>(ctx, c);
                                    if (hide && on) {
                                        set_en->call<void*>(ctx, c, false);
                                        s_hidden.insert((void*)c);
                                        ++changed;
                                    } else if (!hide && !on && s_hidden.contains((void*)c)) {
                                        set_en->call<void*>(ctx, c, true);
                                        ++changed;
                                    }
                                }
                            }
                            if (!hide) {
                                s_hidden.clear();
                            }
                            if (changed > 0 || found != s_last_found) {
                                spdlog::info("[SF6VR] LIGHTSHAFT {} light shafts in the scene, {} {}", found, changed, hide ? "hidden now (VR)" : "shown again");
                                s_last_found = found;
                                s_last_changed = changed;
                            }
                        }
                    }
                }
                const bool fight_now = sm.fight_running();
                if (fight_now != lab.in_fight.load()) {
                    spdlog::info("[SF6VR] FIGHT {}", fight_now ? "started (fight pacing)" : "over (outside-fight pacing)");
                }
                lab.in_fight = fight_now;
                lab.world_pace = sf6vr::Menu::get().s.world_pacing == 1;
            }
            lab.follow_headset((get_runtime()->is_openxr() && m_openxr->ready() && is_hmd_active()) ? (int64_t)m_openxr->frame_state.predictedDisplayPeriod : 0);
            if (const auto f = lab.force_max_fps.load(); f > 0.0f && sdk::Application::get_max_fps() != f) {
                sdk::Application::set_max_fps(f);
            }
            sf6vr_menu_tick();
            lab.wait_presents_before_tick();
            lab.on_tick(sdk::Application::get_max_fps());
            lab.tr('U', m_frame_count, lab.ticks.load());
            break;
        }
        case "UpdateHID"_fnv:
            on_pre_update_hid(entry);
            break;
        case "WaitRendering"_fnv:
            on_pre_wait_rendering(entry);
            break;
        case "BeginRendering"_fnv:
            on_pre_begin_rendering(entry);
            break;
        case "EndRendering"_fnv:
            on_pre_end_rendering(entry);
            break;
        default:
            break;
    }
}

void VR::on_application_entry(void* entry, const char* name, size_t hash) {
    if (!get_runtime()->loaded) {
        return;
    }

    switch (hash) {
        case "UpdateMotion"_fnv:
            sf6vr::Smooth::get().on_update_motion(); // smooth motion: pose fighters half a frame on, on held ticks
            break;
        case "UpdateHID"_fnv:
            on_update_hid(entry);
            break;
        case "WaitRendering"_fnv:
            on_wait_rendering(entry);
            break;
        case "BeginRendering"_fnv:
            on_begin_rendering(entry);
            break;
        case "EndRendering"_fnv:
            on_end_rendering(entry);
            break;
        default:
            break;
    }
}

void VR::on_pre_update_hid(void* entry) {
    if (!get_runtime()->loaded || !is_hmd_active()) {
        return;
    }

    update_action_states();
}

void VR::on_update_hid(void* entry) {
    if (!get_runtime()->loaded || !is_hmd_active()) {
        return;
    }

    {
        const auto& gi = sdk::GameIdentity::get();
        if (!gi.is_re2() && !gi.is_re3()) {
            this->openvr_input_to_re_engine();
        }

        if (gi.is_re8() && get_runtime()->handle_pause) {
            auto padman = sdk::get_managed_singleton<::REManagedObject>(game_namespace("HIDPadManager"));

            if (padman != nullptr) {
                auto merged_pad = sdk::call_object_func_easy<::REManagedObject*>(padman, "get_mergedPad");

                if (merged_pad != nullptr) {
                    auto device = sdk::get_object_field<::REManagedObject*>(merged_pad, "Device");

                    if (device != nullptr && *device != nullptr) {
                        sdk::call_object_func_easy<void*>(*device, "set_Button", via::hid::GamePadButton::CRight);
                    }
                }
            }

            get_runtime()->handle_pause = false;
        }
    }
}

void VR::openvr_input_to_re2_re3(REManagedObject* input_system) {
    if (!get_runtime()->loaded) {
        return;
    }

    const auto& gi = sdk::GameIdentity::get();
    static auto gui_master_type = sdk::find_type_definition(game_namespace("gui.GUIMaster"));
    static auto gui_master_get_instance = gui_master_type->get_method("get_Instance");
    static auto gui_master_get_input = gui_master_type->get_method("get_Input");
    static auto gui_master_input_type = gui_master_get_input->get_return_type();

    // ??????
    static auto input_set_is_trigger_move_up_d = gui_master_input_type->get_method("set_IsTriggerMoveUpD");
    static auto input_set_is_trigger_move_down_d = gui_master_input_type->get_method("set_IsTriggerMoveDownD");

    auto gui_master = gui_master_get_instance->call<::REManagedObject*>(sdk::get_thread_context());
    auto gui_input = gui_master != nullptr ? 
                     gui_master_get_input->call<::REManagedObject*>(sdk::get_thread_context(), gui_master) : 
                     (::REManagedObject*)nullptr;

    auto ctx = sdk::get_thread_context();

    static auto get_lstick_method = sdk::get_object_method(input_system, "get_LStick");
    static auto get_rstick_method = sdk::get_object_method(input_system, "get_RStick");
    auto lstick = get_lstick_method->call<::REManagedObject*>(ctx);
    auto rstick = get_rstick_method->call<::REManagedObject*>(ctx);

    if (lstick == nullptr || rstick == nullptr) {
        return;
    }

    static auto get_button_bits_method = sdk::get_object_method(input_system, "get_ButtonBits");
    auto button_bits_obj = get_button_bits_method->call<::REManagedObject*>(ctx, input_system);

    if (button_bits_obj == nullptr) {
        return;
    }

    static auto get_active_user_input_unit_method = sdk::get_object_method(input_system, "getActiveUserInputUnit");
    auto input_unit_obj = get_active_user_input_unit_method->call<::REManagedObject*>(ctx, input_system);

    if (input_unit_obj == nullptr) {
        return;
    }

    const auto now = std::chrono::steady_clock::now();
    auto is_using_controller = (now - get_last_controller_update()) <= std::chrono::seconds(10);

    const auto is_grip_down = is_action_active(m_action_grip, m_right_joystick);
    const auto is_trigger_down = is_action_active(m_action_trigger, m_right_joystick);
    const auto is_left_grip_down = is_action_active(m_action_grip, m_left_joystick);
    const auto is_left_trigger_down = is_action_active(m_action_trigger, m_left_joystick);
    const auto is_left_joystick_click_down = is_action_active(m_action_joystick_click, m_left_joystick);
    const auto is_right_joystick_click_down = is_action_active(m_action_joystick_click, m_right_joystick);

    const auto is_minimap_down = is_action_active(m_action_minimap, m_left_joystick) || is_action_active(m_action_minimap, m_right_joystick);
    const auto is_left_a_button_down = is_action_active(m_action_a_button, m_left_joystick);
    const auto is_left_b_button_down = !is_minimap_down && is_action_active(m_action_b_button, m_left_joystick);
    const auto is_right_a_button_down = is_action_active(m_action_a_button, m_right_joystick);
    const auto is_right_b_button_down = is_action_active(m_action_b_button, m_right_joystick);

    const auto is_dpad_up_down = is_action_active(m_action_dpad_up, m_left_joystick) || is_action_active(m_action_dpad_up, m_right_joystick);
    const auto is_dpad_right_down = is_action_active(m_action_dpad_right, m_left_joystick) || is_action_active(m_action_dpad_right, m_right_joystick);
    const auto is_dpad_down_down = is_action_active(m_action_dpad_down, m_left_joystick) || is_action_active(m_action_dpad_down, m_right_joystick);
    const auto is_dpad_left_down = is_action_active(m_action_dpad_left, m_left_joystick) || is_action_active(m_action_dpad_left, m_right_joystick);

    const auto is_weapon_dial_down = is_action_active(m_action_weapon_dial, m_left_joystick) || is_action_active(m_action_weapon_dial, m_right_joystick);
    const auto is_re3_dodge_down = is_action_active(m_action_re3_dodge, m_left_joystick) || is_action_active(m_action_re3_dodge, m_right_joystick);
    const auto is_quickturn_down = is_action_active(m_action_re2_quickturn, m_left_joystick) || is_action_active(m_action_re2_quickturn, m_right_joystick);
    const auto is_reset_view_down = is_action_active(m_action_re2_reset_view, m_left_joystick) || is_action_active(m_action_re2_reset_view, m_right_joystick);
    const auto is_change_ammo_down = is_action_active(m_action_re2_change_ammo, m_left_joystick) || is_action_active(m_action_re2_change_ammo, m_right_joystick);
	const auto is_toggle_flashlight_down = is_action_active(m_action_re2_toggle_flashlight, m_left_joystick) || is_action_active(m_action_re2_toggle_flashlight, m_right_joystick);

    const auto is_left_system_button_down = is_action_active(m_action_system_button, m_left_joystick);
    const auto is_right_system_button_down = is_action_active(m_action_system_button, m_right_joystick);

    
    
    if ((gi.is_re2() || gi.is_re3() || gi.is_re8()) && is_toggle_flashlight_down && !m_was_flashlight_toggle_down) {
        ManualFlashlight::g_manual_flashlight->toggle_flashlight();
    }

    if (gi.is_re2() || gi.is_re3() || gi.is_re8()) {
        m_was_flashlight_toggle_down = is_toggle_flashlight_down;
    }


    if (gi.is_re2() || gi.is_re3()) {
        const auto is_firstperson_toggle_down = is_action_active(m_action_re2_firstperson_toggle, m_left_joystick) || is_action_active(m_action_re2_firstperson_toggle, m_right_joystick);

        if (is_firstperson_toggle_down && !m_was_firstperson_toggle_down) {
            FirstPerson::get()->toggle();
        }

        m_was_firstperson_toggle_down = is_firstperson_toggle_down;
    }

    const auto is_gripping_weapon = (gi.is_re2() || gi.is_re3()) ? FirstPerson::get()->was_gripping_weapon() : false;

    // Current actual button bits used by the game
    auto& button_bits_down = *sdk::get_object_field<uint64_t>(button_bits_obj, "Down");
    auto& button_bits_on = *sdk::get_object_field<uint64_t>(button_bits_obj, "On");
    auto& button_bits_up = *sdk::get_object_field<uint64_t>(button_bits_obj, "Up");

    // Set button state based on our own history we keep that doesn't get overwritten by the game
    auto set_button_state = [&](app::ropeway::InputDefine::Kind kind, bool state) {
        const auto kind_uint64 = (uint64_t)kind;

        if (state) {
            m_last_controller_update = now;
            is_using_controller = true;

            button_bits_up &= ~kind_uint64;
            m_button_states_up &= ~kind_uint64;

            // if "On" state is not set
            if ((m_button_states_on.to_ullong() & kind_uint64) == 0) {
                if (m_button_states_down.to_ullong() & kind_uint64) {
                    m_button_states_on |= kind_uint64;
                    m_button_states_down &= ~kind_uint64;

                    button_bits_on |= kind_uint64;
                    button_bits_down &= ~kind_uint64;
                } else {
                    m_button_states_on &= ~kind_uint64;
                    m_button_states_down |= kind_uint64;

                    button_bits_on &= ~kind_uint64;
                    button_bits_down |= kind_uint64;
                }
            } else {
                m_button_states_down &= ~kind_uint64;
                button_bits_down &= ~kind_uint64;

                m_button_states_on |= kind_uint64;
                button_bits_on |= kind_uint64;
            }
        } else {
            if (m_button_states_down.to_ullong() & kind_uint64 || m_button_states_on.to_ullong() & kind_uint64) {
                m_button_states_up |= kind_uint64;
                button_bits_up |= kind_uint64;

                m_last_controller_update = now;
                is_using_controller = true;
            } else if (is_using_controller) {
                m_button_states_up &= ~kind_uint64;
                button_bits_up &= ~kind_uint64;
            }

            // Don't want to screw with the user's input if they aren't actively
            // Using their VR controllers
            if (is_using_controller) {
                button_bits_down &= ~kind_uint64;
                m_button_states_down &= ~kind_uint64;
                
                button_bits_on &= ~kind_uint64;
                m_button_states_on &= ~kind_uint64;
            }
        }
    };

    // Right Grip: Aim, UI Right (RB)
    set_button_state(app::ropeway::InputDefine::Kind::HOLD, is_grip_down);
    set_button_state(app::ropeway::InputDefine::Kind::UI_SHIFT_RIGHT, is_grip_down);

    // Left Grip: Alternate aim (grenades, knives, etc), UI left (LB)
    set_button_state(app::ropeway::InputDefine::Kind::SUPPORT_HOLD, is_left_grip_down && !is_gripping_weapon);   
    set_button_state(app::ropeway::InputDefine::Kind::UI_SHIFT_LEFT, is_left_grip_down);

    // Right Trigger (RB): Attack, Alternate UI right (RT), GE_RTrigBottom (quick time event), GE_RTrigTop (another quick time event)
    set_button_state(app::ropeway::InputDefine::Kind::ATTACK, is_trigger_down);
    set_button_state(app::ropeway::InputDefine::Kind::UI_SHIFT_RIGHT_2, is_trigger_down);
    set_button_state((app::ropeway::InputDefine::Kind)18014398509481984, is_trigger_down);
    set_button_state((app::ropeway::InputDefine::Kind)9007199254740992, is_trigger_down);
    //set_button_state((app::ropeway::InputDefine::Kind)4503599627370496, is_trigger_down);

    // Left Trigger (LB): Alternate UI left (LT), DEFENSE (LB)
    set_button_state(app::ropeway::InputDefine::Kind::UI_SHIFT_LEFT_2, is_left_trigger_down);
    set_button_state(app::ropeway::InputDefine::Kind::DEFENSE, is_left_trigger_down);

    // L3: Sprint
    set_button_state(app::ropeway::InputDefine::Kind::JOG1, is_left_joystick_click_down);

    // R3: Reset camera
    set_button_state(app::ropeway::InputDefine::Kind::RESET_CAMERA, is_reset_view_down);

    // Left B: Inventory, PRESS_START
    set_button_state(app::ropeway::InputDefine::Kind::INVENTORY, is_left_b_button_down);
    set_button_state(app::ropeway::InputDefine::Kind::PRESS_START, is_left_b_button_down);

    // Left A: QUICK_TURN, PRESS_START, CANCEL, DIALOG_CANCEL
    set_button_state(app::ropeway::InputDefine::Kind::QUICK_TURN, is_quickturn_down); // unique, unbound by default as it causes issues
    set_button_state(app::ropeway::InputDefine::Kind::PRESS_START, is_left_a_button_down);
    set_button_state(app::ropeway::InputDefine::Kind::CANCEL, is_left_a_button_down);
    set_button_state(app::ropeway::InputDefine::Kind::DIALOG_CANCEL, is_left_a_button_down);
    
    // Right A: Action, ITEM, PRESS_START, DECIDE, DIALOG_DECIDE, (1 << 51)
    set_button_state(app::ropeway::InputDefine::Kind::ACTION, is_right_a_button_down);
    set_button_state(app::ropeway::InputDefine::Kind::ITEM, is_right_a_button_down);
    set_button_state(app::ropeway::InputDefine::Kind::PRESS_START, is_right_a_button_down);
    set_button_state(app::ropeway::InputDefine::Kind::DECIDE, is_right_a_button_down);
    set_button_state(app::ropeway::InputDefine::Kind::DIALOG_DECIDE, is_right_a_button_down);

    // only allow dodging if there's nothing to interact with nearby
    if (!is_right_a_button_down || (now - m_last_interaction_display) >= std::chrono::milliseconds(200)) {
        set_button_state((app::ropeway::InputDefine::Kind)((uint64_t)1 << 51), is_re3_dodge_down); // RE3 dodge
    } else {
        set_button_state((app::ropeway::InputDefine::Kind)((uint64_t)1 << 51), false); // RE3 dodge
    }
    
    // Right B: Reload, Skip Event, UI_EXCHANGE, UI_RESET, (1 << 52) (that one is RE3 only? don't see it in the enum)
    set_button_state(app::ropeway::InputDefine::Kind::RELOAD, is_right_b_button_down);
    set_button_state(app::ropeway::InputDefine::Kind::SKIP_EVENT, is_right_b_button_down);
    set_button_state(app::ropeway::InputDefine::Kind::UI_EXCHANGE, is_right_b_button_down);
    set_button_state(app::ropeway::InputDefine::Kind::UI_RESET, is_right_b_button_down);
    set_button_state((app::ropeway::InputDefine::Kind)((uint64_t)1 << 52), is_right_b_button_down);

    const auto left_axis = get_left_stick_axis();
    const auto right_axis = get_right_stick_axis();
    const auto left_axis_len = glm::length(left_axis);
    const auto right_axis_len = glm::length(right_axis);

    if (!is_weapon_dial_down) {
        // DPad Up: Shortcut Up
        set_button_state(app::ropeway::InputDefine::Kind::SHORTCUT_UP, is_dpad_up_down);
        set_button_state(app::ropeway::InputDefine::Kind::UI_MAP_UP, is_dpad_up_down);
        set_button_state(app::ropeway::InputDefine::Kind::UI_UP, is_dpad_up_down); // IsTriggerMoveUpD in RE3

        // DPad Right: Shortcut Right
        set_button_state(app::ropeway::InputDefine::Kind::SHORTCUT_RIGHT, is_dpad_right_down);

        // DPad Down: Shortcut Down
        set_button_state(app::ropeway::InputDefine::Kind::SHORTCUT_DOWN, is_dpad_down_down);
        set_button_state(app::ropeway::InputDefine::Kind::UI_MAP_DOWN, is_dpad_down_down);
        set_button_state(app::ropeway::InputDefine::Kind::UI_DOWN, is_dpad_down_down); // IsTriggerMoveDownD in RE3

        // DPad Left: Shortcut Left
        set_button_state(app::ropeway::InputDefine::Kind::SHORTCUT_LEFT, is_dpad_left_down);

        // well this was really annoying to figure out
        if (gi.is_re2()) {
            if (is_dpad_up_down && gui_input != nullptr) {
                input_set_is_trigger_move_up_d->call<void*>(ctx, gui_input, true);
            }

            if (is_dpad_down_down && gui_input != nullptr) {
                input_set_is_trigger_move_down_d->call<void*>(ctx, gui_input, true);
            }
        }
    } else {
        set_button_state(app::ropeway::InputDefine::Kind::SHORTCUT_UP, left_axis.y > 0.9f);
        set_button_state(app::ropeway::InputDefine::Kind::SHORTCUT_RIGHT, left_axis.x > 0.9f);
        set_button_state(app::ropeway::InputDefine::Kind::SHORTCUT_DOWN, left_axis.y < -0.9f);
        set_button_state(app::ropeway::InputDefine::Kind::SHORTCUT_LEFT, left_axis.x < -0.9f);
    }

    // Change Ammo
    set_button_state(app::ropeway::InputDefine::Kind::CHANGE_BULLET, is_change_ammo_down);

    // MiniMap
    set_button_state(app::ropeway::InputDefine::Kind::MINIMAP, is_minimap_down);

    // Left or Right System Button: Pause
    set_button_state(app::ropeway::InputDefine::Kind::PAUSE, is_left_system_button_down || is_right_system_button_down || get_runtime()->handle_pause);
    get_runtime()->handle_pause = false;

    // Fixes QTE bound to triggers
    if (is_using_controller) {
        const auto left_trigger_state = is_left_trigger_down ? 1.0f : 0.0f;
        const auto right_trigger_state = is_trigger_down ? 1.0f : 0.0f;

        static auto set__analog_l_method = sdk::get_object_method(input_unit_obj, "set__AnalogL");
        static auto set__analog_r_method = sdk::get_object_method(input_unit_obj, "set__AnalogR");
        set__analog_l_method->call<void*>(ctx, input_unit_obj, left_trigger_state);
        set__analog_r_method->call<void*>(ctx, input_unit_obj, right_trigger_state);
    }

    bool moved_sticks = false;
    const auto deadzone = m_joystick_deadzone->value();

    if (left_axis_len > deadzone) {
        moved_sticks = true;

        // Override the left stick's axis values to the VR controller's values
        Vector3f axis{ left_axis.x, left_axis.y, 0.0f };

        static auto update_method = sdk::get_object_method(lstick, "update");
        update_method->call<void*>(ctx, lstick, &axis, &axis);
    }

    if (right_axis_len > deadzone) {
        moved_sticks = true;

        // Override the right stick's axis values to the VR controller's values
        Vector3f axis{ right_axis.x, right_axis.y, 0.0f };

        static auto update_method = sdk::get_object_method(rstick, "update");
        update_method->call<void*>(ctx, rstick, &axis, &axis);
    }

    if (moved_sticks) {
        auto new_pos = get_position(vr::k_unTrackedDeviceIndex_Hmd);

        const auto delta = sdk::Application::get()->get_delta_time();
        const auto highest_length = std::max<float>(glm::length(right_axis), glm::length(left_axis));

        new_pos.y = m_standing_origin.y;
        // Don't set the Y because it would look really strange
        m_standing_origin = glm::lerp(m_standing_origin, new_pos, ((float)highest_length * delta) * 0.01f);
    }

    set_button_state(app::ropeway::InputDefine::Kind::MOVE, left_axis_len > deadzone);
    set_button_state(app::ropeway::InputDefine::Kind::UI_L_STICK, left_axis_len > deadzone);

    set_button_state(app::ropeway::InputDefine::Kind::WATCH, right_axis_len > deadzone);
    set_button_state(app::ropeway::InputDefine::Kind::UI_R_STICK, right_axis_len > deadzone);
    //set_button_state(app::ropeway::InputDefine::Kind::RUN, right_axis_len > 0.01f);

    // Causes the right stick to take effect properly
    if (is_using_controller) {
        static auto set_input_mode_method = sdk::get_object_method(input_system, "set_InputMode");
        set_input_mode_method->call<void*>(ctx, input_system, app::ropeway::InputDefine::InputMode::Pad);
    }
}

void VR::openvr_input_to_re_engine() {
    // TODO: Get the "merged pad" and actually modify some inputs!

    const auto left_axis = get_left_stick_axis();
    const auto right_axis = get_right_stick_axis();
    const auto left_axis_len = glm::length(left_axis);
    const auto right_axis_len = glm::length(right_axis);
    const auto now = std::chrono::steady_clock::now();

    bool moved_sticks = false;

    if (left_axis_len > m_joystick_deadzone->value()) {
        moved_sticks = true;
    }

    if (right_axis_len > m_joystick_deadzone->value()) {
        moved_sticks = true;
    }

    if (moved_sticks) {
        auto new_pos = get_position(vr::k_unTrackedDeviceIndex_Hmd);

        const auto delta = sdk::Application::get()->get_delta_time();
        const auto highest_length = std::max<float>(glm::length(right_axis), glm::length(left_axis));

        new_pos.y = m_standing_origin.y;
        // Don't set the Y because it would look really strange
        m_standing_origin = glm::lerp(m_standing_origin, new_pos, ((float)highest_length * delta) * 0.01f);
        m_last_controller_update = now;
    }

    for (auto& it : m_action_handles) {
        if (is_action_active(it.second, m_left_joystick) || is_action_active(it.second, m_right_joystick)) {
            m_last_controller_update = now;
        }
    }
}

void VR::on_draw_ui() {
    // create VR tree entry in menu (imgui)
    if (get_runtime()->loaded) {
        ImGui::SetNextItemOpen(m_has_hw_scheduling, ImGuiCond_::ImGuiCond_FirstUseEver);
    } else {
        if (m_openvr->error && !m_openvr->dll_missing) {
            ImGui::SetNextItemOpen(true, ImGuiCond_::ImGuiCond_FirstUseEver);
        } else {
            ImGui::SetNextItemOpen(false, ImGuiCond_::ImGuiCond_FirstUseEver);
        }
    }

    if (!ImGui::CollapsingHeader(get_name().data())) {
        return;
    }

    auto display_error = [](auto& runtime, std::string dll_name) {
        if (runtime == nullptr || !runtime->error && runtime->loaded) {
            return;
        }

        if (runtime->error && runtime->dll_missing) {
            ImGui::TextWrapped("%s not loaded: %s not found", runtime->name().data(), dll_name.data());
            ImGui::TextWrapped("Please drop the %s file into the game's directory if you want to use %s", dll_name.data(), runtime->name().data());
        } else if (runtime->error) {
            ImGui::TextWrapped("%s not loaded: %s", runtime->name().data(), runtime->error->c_str());
        } else {
            ImGui::TextWrapped("%s not loaded: Unknown error", runtime->name().data());
        }

        ImGui::Separator();
    };

    display_error(m_openxr, "openxr_loader.dll");
    display_error(m_openvr, "openvr_api.dll");

    if (!get_runtime()->loaded) {
        ImGui::TextWrapped("No runtime loaded.");
        return;
    }

    ImGui::TextWrapped("Hardware scheduling: %s", m_has_hw_scheduling ? "Enabled" : "Disabled");

    if (m_has_hw_scheduling) {
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.0f, 0.0f, 1.0f));
        ImGui::TextWrapped("WARNING: Hardware-accelerated GPU scheduling is enabled. This will cause the game to run slower.");
        ImGui::TextWrapped("Go into your Windows Graphics settings and disable \"Hardware-accelerated GPU scheduling\"");
        ImGui::PopStyleColor();
    }

    ImGui::Separator();

    ImGui::TextWrapped("VR Runtime: %s", get_runtime()->name().data());
    ImGui::TextWrapped("Render Resolution: %d x %d", get_runtime()->get_width(), get_runtime()->get_height());

    if (get_runtime()->is_openvr()) {
        ImGui::TextWrapped("Resolution can be changed in SteamVR");
    } else if (get_runtime()->is_openxr()) {
        if (ImGui::TreeNode("Bindings")) {
            m_openxr->display_bindings_editor();
            ImGui::TreePop();
        }

        if (m_resolution_scale->draw("Resolution Scale")) {
            m_openxr->resolution_scale = m_resolution_scale->value();
        }
    }
    
    ImGui::Combo("Sync Mode", (int*)&get_runtime()->custom_stage, "Early\0Late\0Very Late\0");
    ImGui::Separator();

    if (ImGui::Button("Set Standing Height")) {
        m_standing_origin.y = get_position(0).y;
    }

    if (ImGui::Button("Set Standing Origin") || m_set_standing_key->is_key_down_once()) {
        m_standing_origin = get_position(0);
    }

    if (ImGui::Button("Recenter View") || m_recenter_view_key->is_key_down_once()) {
        recenter_view();
    }

    if (ImGui::Button("Reinitialize Runtime")) {
        get_runtime()->wants_reinitialize = true;
    }

    //ImGui::DragFloat4("Right Bounds", (float*)&m_right_bounds, 0.005f, -2.0f, 2.0f);
    //ImGui::DragFloat4("Left Bounds", (float*)&m_left_bounds, 0.005f, -2.0f, 2.0f);

    ImGui::Separator();

    m_set_standing_key->draw("Set Standing Origin Key");
    m_recenter_view_key->draw("Recenter View Key");

    ImGui::Separator();

    m_use_afr->draw("Use AFR");
    m_decoupled_pitch->draw("Decoupled Camera Pitch");

    if (ImGui::Checkbox("Positional Tracking", &m_positional_tracking)) {
    }

    m_hmd_oriented_audio->draw("Head Oriented Audio");
    m_use_custom_view_distance->draw("Use Custom View Distance");
    m_view_distance->draw("View Distance/FarZ");
    m_motion_controls_inactivity_timer->draw("Inactivity Timer");
    m_joystick_deadzone->draw("Joystick Deadzone");

    m_ui_scale_option->draw("2D UI Scale");
    m_ui_distance_option->draw("2D UI Distance");
    m_world_ui_scale_option->draw("World-Space UI Scale");

    ImGui::DragFloat3("Overlay Rotation", (float*)&m_overlay_rotation, 0.01f, -360.0f, 360.0f);
    ImGui::DragFloat3("Overlay Position", (float*)&m_overlay_position, 0.01f, -100.0f, 100.0f);

    ImGui::Separator();
    ImGui::Text("Graphical Options");

    m_force_fps_settings->draw("Force Uncap FPS");
    m_force_aa_settings->draw("Force Disable TAA");
    m_force_motionblur_settings->draw("Force Disable Motion Blur");
    m_force_vsync_settings->draw("Force Disable V-Sync");
    m_force_lensdistortion_settings->draw("Force Disable Lens Distortion");
    m_force_volumetrics_settings->draw("Force Disable Volumetrics");
    m_force_lensflares_settings->draw("Force Disable Lens Flares");
    m_force_dynamic_shadows_settings->draw("Force Enable Dynamic Shadows");
    m_allow_engine_overlays->draw("Allow Engine Overlays");
    m_enable_asynchronous_rendering->draw("Enable Asynchronous Rendering");

    if (ImGui::TreeNode("Desktop Recording Fix")) {
        ImGui::PushID("Desktop");
        m_desktop_fix->draw("Enabled");
        m_desktop_fix_skip_present->draw("Skip Present");
        ImGui::PopID();
        ImGui::TreePop();
    }

    ImGui::Separator();
    ImGui::Text("Debug info");
    ImGui::Checkbox("Disable Projection Matrix Override", &m_disable_projection_matrix_override);
    ImGui::Checkbox("Disable GUI Projection Matrix Override", &m_disable_gui_camera_projection_matrix_override);
    ImGui::Checkbox("Disable View Matrix Override", &m_disable_view_matrix_override);
    ImGui::Checkbox("Disable Backbuffer Size Override", &m_disable_backbuffer_size_override);
    ImGui::Checkbox("Disable Temporal Fix", &m_disable_temporal_fix);
    ImGui::Checkbox("Disable Post Effect Fix", &m_disable_post_effect_fix);
    
    const double min_ = 0.0;
    const double max_ = 25.0;
    ImGui::SliderScalar("Prediction Scale", ImGuiDataType_Double, &m_openxr->prediction_scale, &min_, &max_);

    ImGui::DragFloat4("Raw Left", (float*)&m_raw_projections[0], 0.01f, -100.0f, 100.0f);
    ImGui::DragFloat4("Raw Right", (float*)&m_raw_projections[1], 0.01f, -100.0f, 100.0f);

    // convert m_avg_input_delay (std::chrono::nanoseconds) to milliseconds (float)
    auto duration_float = std::chrono::duration<float, std::milli>(m_avg_input_delay).count();

    ImGui::DragFloat("Avg Input Processing Delay (MS)", &duration_float, 0.00001f);
}

void VR::on_device_reset() {
    std::scoped_lock _{m_openxr->sync_mtx};

    spdlog::info("VR: on_device_reset");
    m_backbuffer_inconsistency = false;
    if (g_framework->is_dx11()) {
        m_d3d11.on_reset(this);
    }

    if (g_framework->is_dx12()) {
        m_d3d12.on_reset(this);
    }

    m_overlay_component.on_reset();

    // so i guess device resets can happen between begin and end rendering...
    if (m_in_render) {
        spdlog::info("VR: on_device_reset: in_render");

        // what the fuck
        if (m_needs_camera_restore) {
            spdlog::info("VR: on_device_reset: needs_camera_restore");
            restore_camera();
        }
    }

    if (inside_on_end) {
        spdlog::info("VR: on_device_reset: inside_on_end");
    }
}

void VR::on_config_load(const utility::Config& cfg) {
    for (IModValue& option : m_options) {
        option.config_load(cfg);
    }

    // Run the rest of OpenXR initialization code here that depends on config values
    if (get_runtime()->is_openxr() && get_runtime()->loaded) {
        spdlog::info("[VR] Finishing up OpenXR initialization");

        m_openxr->resolution_scale = m_resolution_scale->value();
        initialize_openxr_swapchains();

        // SF6VR: from now on the game's swap chain is created at the eye size (D3D12Hook::resize_buffers)
        extern std::atomic<uint32_t> g_sf6vr_forced_backbuffer_w;
        extern std::atomic<uint32_t> g_sf6vr_forced_backbuffer_h;
        spdlog::info("[SF6VR] {}", sf6vr::startup_log());
        {
            // remember this eye size for the next start (SF6Startup.hpp writes it into config.ini before the game reads it)
            const auto exe = utility::get_module_path(utility::get_executable());
            {
                // v1.0: a fresh install has no reframework\\data folder yet; without it the cache was never written
                const auto cache = sf6vr::eyesize_cache(std::filesystem::path{exe.value_or("")}.parent_path());
                std::error_code dec{};
                std::filesystem::create_directories(cache.parent_path(), dec);
                std::ofstream{cache} << get_hmd_width() << " " << get_hmd_height() << "\n";
            }
            const auto dir = std::filesystem::path{exe.value_or("")}.parent_path();
            std::ifstream in{dir / "config.ini", std::ios::binary};
            if (in) {
                std::stringstream ss{};
                ss << in.rdbuf();
                in.close();
                auto text = ss.str();
                const auto note = sf6vr::set_window_resolution(text, get_hmd_width(), get_hmd_height());
                std::ofstream{dir / "config.ini", std::ios::binary | std::ios::trunc} << text;
                spdlog::info("[SF6VR] EYESIZE saved {}x{} for the next start; config.ini: {}", get_hmd_width(), get_hmd_height(), note);
            }
        }
        spdlog::info("[SF6VR] EYESIZE eye size {}x{} (runtime's size times Resolution {:.2f}); the game's picture is stretched to it if it differs",
            get_hmd_width(), get_hmd_height(), m_resolution_scale->value());
    }

    if (m_motion_controls_inactivity_timer->value() <= 10.0f) {
        m_motion_controls_inactivity_timer->value() = 30.0f;
    }
}

void VR::on_config_save(utility::Config& cfg) {
    for (IModValue& option : m_options) {
        option.config_save(cfg);
    }
}

Vector4f VR::get_position(uint32_t index) const {
    if (index >= vr::k_unMaxTrackedDeviceCount) {
        return Vector4f{};
    }

    std::shared_lock _{ get_runtime()->pose_mtx };
    std::shared_lock __{ get_runtime()->eyes_mtx };

    return get_position_unsafe(index);
}

Vector4f VR::get_velocity(uint32_t index) const {
    if (index >= vr::k_unMaxTrackedDeviceCount) {
        return Vector4f{};
    }

    std::shared_lock _{ get_runtime()->pose_mtx };

    return get_velocity_unsafe(index);
}

Vector4f VR::get_angular_velocity(uint32_t index) const {
    if (index >= vr::k_unMaxTrackedDeviceCount) {
        return Vector4f{};
    }

    std::shared_lock _{ get_runtime()->pose_mtx };

    return get_angular_velocity_unsafe(index);
}

Vector4f VR::get_position_unsafe(uint32_t index) const {
    if (get_runtime()->is_openvr()) {
        if (index >= vr::k_unMaxTrackedDeviceCount) {
            return Vector4f{};
        }

        auto& pose = get_openvr_poses()[index];
        auto matrix = Matrix4x4f{ *(Matrix3x4f*)&pose.mDeviceToAbsoluteTracking };
        auto result = glm::rowMajor4(matrix)[3];
        result.w = 1.0f;

        return result;
    } else if (get_runtime()->is_openxr()) {
        if (index >= 3) {
            return Vector4f{};
        }

        // HMD position
        if (index == 0 && !m_openxr->stage_views.empty()) {
            return Vector4f{ *(Vector3f*)&m_openxr->view_space_location.pose.position, 1.0f };
        } else if (index > 0) {
            return Vector4f{ *(Vector3f*)&m_openxr->hands[index-1].location.pose.position, 1.0f };
        }

        return Vector4f{};
    } 

    return Vector4f{};
}

Vector4f VR::get_velocity_unsafe(uint32_t index) const {
    if (get_runtime()->is_openvr()) {
        if (index >= vr::k_unMaxTrackedDeviceCount) {
            return Vector4f{};
        }

        const auto& pose = get_openvr_poses()[index];
        const auto& velocity = pose.vVelocity;

        return Vector4f{ velocity.v[0], velocity.v[1], velocity.v[2], 0.0f };
    } else if (get_runtime()->is_openxr()) {
        if (index >= 3) {
            return Vector4f{};
        }

        // todo: implement HMD velocity
        if (index == 0) {
            return Vector4f{};
        }

        return Vector4f{ *(Vector3f*)&m_openxr->hands[index-1].velocity.linearVelocity, 0.0f };
    }

    return Vector4f{};
}

Vector4f VR::get_angular_velocity_unsafe(uint32_t index) const {
    if (get_runtime()->is_openvr()) {
        if (index >= vr::k_unMaxTrackedDeviceCount) {
            return Vector4f{};
        }

        const auto& pose = get_openvr_poses()[index];
        const auto& angular_velocity = pose.vAngularVelocity;

        return Vector4f{ angular_velocity.v[0], angular_velocity.v[1], angular_velocity.v[2], 0.0f };
    } else if (get_runtime()->is_openxr()) {
        if (index >= 3) {
            return Vector4f{};
        }

        // todo: implement HMD velocity
        if (index == 0) {
            return Vector4f{};
        }
    
        return Vector4f{ *(Vector3f*)&m_openxr->hands[index-1].velocity.angularVelocity, 0.0f };
    }

    return Vector4f{};
}

Matrix4x4f VR::get_rotation(uint32_t index) const {
    if (get_runtime()->is_openvr()) {
        if (index >= vr::k_unMaxTrackedDeviceCount) {
            return glm::identity<Matrix4x4f>();
        }

        std::shared_lock _{ get_runtime()->pose_mtx };

        auto& pose = get_openvr_poses()[index];
        auto matrix = Matrix4x4f{ *(Matrix3x4f*)&pose.mDeviceToAbsoluteTracking };
        return glm::extractMatrixRotation(glm::rowMajor4(matrix));
    } else if (get_runtime()->is_openxr()) {
        std::shared_lock _{ get_runtime()->pose_mtx };
        std::shared_lock __{ get_runtime()->eyes_mtx };

        // HMD rotation
        if (index == 0 && !m_openxr->stage_views.empty()) {
            const auto lab_yaw = sf6lab::Lab::get().head_yaw.load();
            const auto lab_pitch = sf6lab::Lab::get().head_pitch.load();
            if (lab_yaw != 0.0f || lab_pitch != 0.0f) { // SF6VR lab: fake head turn
                return Matrix4x4f{*(glm::quat*)&m_openxr->view_space_location.pose.orientation} *
                    glm::eulerAngleYX(glm::radians(lab_yaw), glm::radians(lab_pitch));
            }
            return Matrix4x4f{*(glm::quat*)&m_openxr->view_space_location.pose.orientation};
            //return Matrix4x4f{*(glm::quat*)&m_openxr->stage_views[0].pose.orientation};
        } else if (index > 0) {
            if (index == VRRuntime::Hand::LEFT+1) {
                return Matrix4x4f{*(glm::quat*)&m_openxr->hands[VRRuntime::Hand::LEFT].location.pose.orientation};
            } else if (index == VRRuntime::Hand::RIGHT+1) {
                return Matrix4x4f{*(glm::quat*)&m_openxr->hands[VRRuntime::Hand::RIGHT].location.pose.orientation};
            }
        }

        return glm::identity<Matrix4x4f>();
    }

    return glm::identity<Matrix4x4f>();
}

Matrix4x4f VR::get_transform(uint32_t index) const {
    if (get_runtime()->is_openvr()) {
        if (index >= vr::k_unMaxTrackedDeviceCount) {
            return glm::identity<Matrix4x4f>();
        }

        std::shared_lock _{ get_runtime()->pose_mtx };

        auto& pose = get_openvr_poses()[index];
        auto matrix = Matrix4x4f{ *(Matrix3x4f*)&pose.mDeviceToAbsoluteTracking };
        return glm::rowMajor4(matrix);
    } else if (get_runtime()->is_openxr()) {
        std::shared_lock _{ get_runtime()->pose_mtx };

        // HMD rotation
        if (index == 0 && !m_openxr->stage_views.empty()) {
            auto mat = Matrix4x4f{*(glm::quat*)&m_openxr->view_space_location.pose.orientation};
            mat[3] = Vector4f{*(Vector3f*)&m_openxr->view_space_location.pose.position, 1.0f};
            return mat;
        } else if (index > 0) {
            if (index == VRRuntime::Hand::LEFT+1) {
                auto mat = Matrix4x4f{*(glm::quat*)&m_openxr->hands[VRRuntime::Hand::LEFT].location.pose.orientation};
                mat[3] = Vector4f{*(Vector3f*)&m_openxr->hands[VRRuntime::Hand::LEFT].location.pose.position, 1.0f};
                return mat;
            } else if (index == VRRuntime::Hand::RIGHT+1) {
                auto mat = Matrix4x4f{*(glm::quat*)&m_openxr->hands[VRRuntime::Hand::RIGHT].location.pose.orientation};
                mat[3] = Vector4f{*(Vector3f*)&m_openxr->hands[VRRuntime::Hand::RIGHT].location.pose.position, 1.0f};
                return mat;
            }
        }
    }

    return glm::identity<Matrix4x4f>();
}

vr::HmdMatrix34_t VR::get_raw_transform(uint32_t index) const {
    if (get_runtime()->is_openvr()) {
        if (index >= vr::k_unMaxTrackedDeviceCount) {
            return vr::HmdMatrix34_t{};
        }

        std::shared_lock _{ get_runtime()->pose_mtx };

        auto& pose = get_openvr_poses()[index];
        return pose.mDeviceToAbsoluteTracking;
    } else {
        spdlog::error("VR: get_raw_transform: not implemented for {}", get_runtime()->name());
        return vr::HmdMatrix34_t{};
    }
}

bool VR::is_action_active(vr::VRActionHandle_t action, vr::VRInputValueHandle_t source) const {
    if (!get_runtime()->loaded) {
        return false;
    }
    
    bool active = false;

    if (get_runtime()->is_openvr()) {
        vr::InputDigitalActionData_t data{};
        vr::VRInput()->GetDigitalActionData(action, &data, sizeof(data), source);

        active = data.bActive && data.bState;
    } else if (get_runtime()->is_openxr()) {
        active = m_openxr->is_action_active((XrAction)action, (VRRuntime::Hand)source);
    }

    if (!active && action == m_action_minimap) {
        active = is_action_active(m_action_b_button, m_left_joystick) && is_hand_behind_head(VRRuntime::Hand::LEFT);
    }

    return active;
}

Vector2f VR::get_joystick_axis(vr::VRInputValueHandle_t handle) const {
    if (!get_runtime()->loaded) {
        return Vector2f{};
    }

    if (get_runtime()->is_openvr()) {
        vr::InputAnalogActionData_t data{};
        vr::VRInput()->GetAnalogActionData(m_action_joystick, &data, sizeof(data), handle);

        const auto deadzone = m_joystick_deadzone->value();
        const auto out = Vector2f{ data.x, data.y };

        return glm::length(out) > deadzone ? out : Vector2f{};
    } else if (get_runtime()->is_openxr()) {
        if (handle == (vr::VRInputValueHandle_t)VRRuntime::Hand::LEFT) {
            auto out = m_openxr->get_left_stick_axis();
            return glm::length(out) > m_joystick_deadzone->value() ? out : Vector2f{};
        } else if (handle == (vr::VRInputValueHandle_t)VRRuntime::Hand::RIGHT) {
            auto out = m_openxr->get_right_stick_axis();
            return glm::length(out) > m_joystick_deadzone->value() ? out : Vector2f{};
        }
    }

    return Vector2f{};
}

Vector2f VR::get_left_stick_axis() const {
    return get_joystick_axis(m_left_joystick);
}

Vector2f VR::get_right_stick_axis() const {
    return get_joystick_axis(m_right_joystick);
}

void VR::trigger_haptic_vibration(float seconds_from_now, float duration, float frequency, float amplitude, vr::VRInputValueHandle_t source) {
    if (!get_runtime()->loaded || !is_using_controllers()) {
        return;
    }

    if (get_runtime()->is_openvr()) {
        vr::VRInput()->TriggerHapticVibrationAction(m_action_haptic, seconds_from_now, duration, frequency, amplitude, source);
    } else if (get_runtime()->is_openxr()) {
        m_openxr->trigger_haptic_vibration(duration, frequency, amplitude, (VRRuntime::Hand)source);
    }
}
