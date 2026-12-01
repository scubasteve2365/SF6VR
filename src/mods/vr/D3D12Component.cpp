#include <openvr.h>
#include <utility/ScopeGuard.hpp>

#include "../VR.hpp"

#include <../../directxtk12-src/Inc/ResourceUploadBatch.h>
#include <../../directxtk12-src/Inc/RenderTargetState.h>

#include "D3D12Component.hpp"
#include <common/xr_linear.h>
#include <glm/gtc/type_ptr.hpp>
#include <../../directxtk12-src/Inc/SpriteBatch.h>
#include <../../directxtk12-src/Inc/DescriptorHeap.h>
#include <../../directxtk12-src/Inc/Effects.h>
#include <../../directxtk12-src/Inc/PrimitiveBatch.h>
#include <../../directxtk12-src/Inc/VertexTypes.h>
#include <../../directxtk12-src/Inc/CommonStates.h>

#include <../../directxtk12-src/Inc/ScreenGrab.h>
#include <wincodec.h>
#include "SF6Lab.hpp" // SF6VR feasibility lab
#include "SF6Menu.hpp"

// SF6VR: fill one of OpenXR::sf6_quads from a region of a D3D12 texture (swapchain made on first use).
namespace {
struct Sf6QuadImages {
    std::vector<XrSwapchainImageD3D12KHR> images{};
    std::vector<std::unique_ptr<d3d12::CommandContext>> cmds{};
};
std::array<Sf6QuadImages, 2> g_sf6_quad_images{};

bool sf6_fill_quad(runtimes::OpenXR* oxr, int qi, ID3D12Resource* src, D3D12_RESOURCE_STATES src_state, const D3D12_BOX& box, int32_t sw_w, int32_t sw_h) {
    auto& q = oxr->sf6_quads[qi];
    auto& imgs = g_sf6_quad_images[qi];
    if (q.swapchain == XR_NULL_HANDLE || q.owner != oxr->session) {
        XrSwapchainCreateInfo ci{XR_TYPE_SWAPCHAIN_CREATE_INFO};
        ci.arraySize = 1;
        ci.format = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
        ci.width = sw_w;
        ci.height = sw_h;
        ci.mipCount = 1;
        ci.faceCount = 1;
        ci.sampleCount = 1;
        ci.usageFlags = XR_SWAPCHAIN_USAGE_SAMPLED_BIT | XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_TRANSFER_DST_BIT;
        if (auto r = xrCreateSwapchain(oxr->session, &ci, &q.swapchain); r != XR_SUCCESS) {
            static int s_fail = 0;
            if (s_fail++ < 3) spdlog::error("[SF6VR] QUAD {} xrCreateSwapchain failed: {}", qi, oxr->get_result_string(r));
            q.swapchain = XR_NULL_HANDLE;
            return false;
        }
        uint32_t n = 0;
        xrEnumerateSwapchainImages(q.swapchain, 0, &n, nullptr);
        imgs.images.assign(n, XrSwapchainImageD3D12KHR{XR_TYPE_SWAPCHAIN_IMAGE_D3D12_KHR});
        xrEnumerateSwapchainImages(q.swapchain, n, &n, (XrSwapchainImageBaseHeader*)imgs.images.data());
        imgs.cmds.clear();
        for (uint32_t i = 0; i < n; ++i) {
            imgs.cmds.push_back(std::make_unique<d3d12::CommandContext>());
            imgs.cmds.back()->setup(L"SF6VR quad copy");
        }
        q.owner = oxr->session;
        q.width = sw_w;
        q.height = sw_h;
        spdlog::info("[SF6VR] QUAD {} swapchain {}x{}, {} images ({})", qi, sw_w, sw_h, n, qi == 0 ? "menu" : "HUD");
    }

    uint32_t index = 0;
    XrSwapchainImageAcquireInfo ai{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
    if (xrAcquireSwapchainImage(q.swapchain, &ai, &index) != XR_SUCCESS) {
        return false;
    }
    XrSwapchainImageWaitInfo wi{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};
    wi.timeout = XR_INFINITE_DURATION;
    if (xrWaitSwapchainImage(q.swapchain, &wi) != XR_SUCCESS) {
        return false;
    }
    D3D12_BOX b = box;
    b.right = (std::min)(b.right, b.left + (UINT)q.width);
    b.bottom = (std::min)(b.bottom, b.top + (UINT)q.height);
    auto& c = *imgs.cmds[index];
    c.wait(INFINITE);
    c.copy_region(src, imgs.images[index].texture, &b, src_state, D3D12_RESOURCE_STATE_RENDER_TARGET);
    c.execute();
    XrSwapchainImageReleaseInfo ri{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
    xrReleaseSwapchainImage(q.swapchain, &ri);
    q.used_width = (int32_t)(b.right - b.left);
    q.used_height = (int32_t)(b.bottom - b.top);
    return true;
}

XrPosef sf6_pose(const sf6vr::Pose& p) {
    XrPosef x{};
    x.orientation = {p.qx, p.qy, p.qz, p.qw};
    x.position = {p.px, p.py, p.pz};
    return x;
}
}

// SF6VR: on Virtual Desktop the menu is drawn into each eye image at its room-fixed spot, seen from that eye's pose
// (after Pragmata VR's menu compositor, Steve's own code)
struct Sf6MenuPaste {
    std::unique_ptr<DirectX::DX12::SpriteBatch> batch{};
    DXGI_FORMAT batch_format{DXGI_FORMAT_UNKNOWN};
    d3d12::TextureContext imgui_ctx{};
    ID3D12Resource* imgui_res{nullptr};
    std::unique_ptr<DirectX::DescriptorHeap> rtv_heap{};
    std::array<ID3D12Resource*, 8> rtv_res{};
    d3d12::CommandContext cmds{};
    bool ready{false}, failed{false};
    // v1.0.1: the menu as a real 3D quad (perspective), so it stays fixed in the room when the head turns or tilts
    std::unique_ptr<DirectX::CommonStates> states{};
    std::unique_ptr<DirectX::BasicEffect> effect{};
    std::unique_ptr<DirectX::PrimitiveBatch<DirectX::VertexPositionTexture>> prim{};
    DXGI_FORMAT effect_format{DXGI_FORMAT_UNKNOWN};
    bool effect_failed{false};
};
static Sf6MenuPaste g_sf6_paste{};

static void sf6_paste_menu(runtimes::OpenXR* oxr, ID3D12Resource* target, int eye) {
    auto& menu = sf6vr::Menu::get();
    auto& m = g_sf6_paste;
    const float w = menu.rect_w.load(), h = menu.rect_h.load();
    if (m.failed || target == nullptr || !menu.open.load() || !menu.picture_steady.load() || w < 8.0f || h < 8.0f || !menu.anchors_set ||
        oxr->stage_views.size() < 2) {
        return;
    }
    auto& rt = g_framework->get_rendertarget_d3d12();
    if (rt == nullptr) {
        return;
    }
    auto& hook = g_framework->get_d3d12_hook();
    auto device = hook->get_device();
    const auto td = target->GetDesc();
    const auto rd = rt->GetDesc();
    try {
        if (m.batch == nullptr || m.batch_format != td.Format) {
            DirectX::ResourceUploadBatch upload{device};
            upload.Begin();
            DirectX::RenderTargetState out{td.Format, DXGI_FORMAT_UNKNOWN};
            DirectX::SpriteBatchPipelineStateDescription pd{out};
            m.batch = std::make_unique<DirectX::DX12::SpriteBatch>(device, upload, pd);
            upload.End(hook->get_command_queue()).wait();
            m.batch_format = td.Format;
            spdlog::info("[SF6VR] PICTURE menu painter ready for eye format {}", (int)td.Format);
        }
        if (!m.effect_failed && (m.effect == nullptr || m.effect_format != td.Format)) {
            try {
                if (m.states == nullptr) {
                    m.states = std::make_unique<DirectX::CommonStates>(device);
                }
                DirectX::RenderTargetState out{td.Format, DXGI_FORMAT_UNKNOWN};
                DirectX::EffectPipelineStateDescription ed{&DirectX::VertexPositionTexture::InputLayout, DirectX::CommonStates::AlphaBlend,
                    DirectX::CommonStates::DepthNone, DirectX::CommonStates::CullNone, out};
                m.effect = std::make_unique<DirectX::BasicEffect>(device, DirectX::EffectFlags::Texture, ed);
                m.prim = std::make_unique<DirectX::PrimitiveBatch<DirectX::VertexPositionTexture>>(device);
                m.effect_format = td.Format;
                spdlog::info("[SF6VR] PICTURE menu 3D painter ready for eye format {}", (int)td.Format);
            } catch (...) {
                m.effect.reset();
                m.prim.reset();
                m.effect_failed = true;
                spdlog::error("[SF6VR] PICTURE menu 3D painter failed: flat painter used");
            }
        }
        if (m.imgui_res != rt.Get()) {
            m.imgui_ctx.setup(device, rt.Get(), std::nullopt, std::nullopt, L"SF6VR menu source");
            m.imgui_res = rt.Get();
        }
        if (m.rtv_heap == nullptr) {
            m.rtv_heap = std::make_unique<DirectX::DescriptorHeap>(device, D3D12_DESCRIPTOR_HEAP_TYPE_RTV, D3D12_DESCRIPTOR_HEAP_FLAG_NONE, m.rtv_res.size());
        }
        if (!m.ready) {
            m.ready = m.cmds.setup(L"SF6VR menu paste");
            if (!m.ready) {
                m.failed = true;
                return;
            }
        }
    } catch (...) {
        spdlog::error("[SF6VR] PICTURE menu painter setup failed: the menu will not show on Virtual Desktop");
        m.failed = true;
        return;
    }
    size_t slot = 0;
    for (; slot < m.rtv_res.size(); ++slot) {
        if (m.rtv_res[slot] == target || m.rtv_res[slot] == nullptr) {
            break;
        }
    }
    if (slot == m.rtv_res.size()) {
        slot = 0;
    }
    if (m.rtv_res[slot] != target) {
        device->CreateRenderTargetView(target, nullptr, m.rtv_heap->GetCpuHandle(slot));
        m.rtv_res[slot] = target;
    }

    // panel corners in stage space
    const auto& s = menu.s;
    const auto p = sf6vr::Menu::panel_pose(menu.menu_anchor, s.menu_x, s.menu_y, s.menu_dist);
    const float yaw = 2.0f * std::atan2(p.qy, p.qw);
    const glm::vec3 center{p.px, p.py, p.pz};
    const float half_w = 0.5f * s.menu_size, half_h = half_w * h / w;
    const glm::vec3 right{std::cos(yaw) * half_w, 0.0f, -std::sin(yaw) * half_w};
    const glm::vec3 up{0.0f, half_h, 0.0f};

    // this eye's view (the pose the frame is submitted with) and projection
    const auto& v = oxr->stage_views[eye];
    const glm::quat q{v.pose.orientation.w, v.pose.orientation.x, v.pose.orientation.y, v.pose.orientation.z};
    glm::mat4 eye_world = glm::mat4_cast(q);
    eye_world[3] = glm::vec4{v.pose.position.x, v.pose.position.y, v.pose.position.z, 1.0f};
    XrMatrix4x4f proj{};
    XrMatrix4x4f_CreateProjection(&proj, GRAPHICS_D3D, std::tan(v.fov.angleLeft), std::tan(v.fov.angleRight), std::tan(v.fov.angleUp),
        std::tan(v.fov.angleDown), 0.05f, 100.0f);
    const glm::mat4 view_proj = glm::make_mat4(proj.m) * glm::inverse(eye_world);
    const float tw = (float)td.Width, th = (float)td.Height;
    bool ok = true;
    auto to_screen = [&](const glm::vec3& pt) {
        const glm::vec4 c = view_proj * glm::vec4{pt, 1.0f};
        if (c.w <= 1e-4f) {
            ok = false;
            return glm::vec2{0.0f};
        }
        return glm::vec2{(c.x / c.w + 1.0f) * 0.5f * tw, (1.0f - c.y / c.w) * 0.5f * th};
    };
    const auto c = to_screen(center);
    const auto r0 = to_screen(center - right), r1 = to_screen(center + right);
    const auto u0 = to_screen(center - up), u1 = to_screen(center + up);
    if (!ok) {
        return;
    }
    const glm::vec2 across = r1 - r0, down = u0 - u1;
    const float dw = glm::length(across), dh = glm::length(down);
    if (dw < 1.0f || dh < 1.0f) {
        return;
    }
    const float roll = std::atan2(across.y, across.x);

    RECT src{(LONG)menu.rect_x.load(), (LONG)menu.rect_y.load(), (LONG)(menu.rect_x.load() + w), (LONG)(menu.rect_y.load() + h)};
    m.cmds.wait(INFINITE);
    auto cl = m.cmds.cmd_list.Get();
    D3D12_RESOURCE_BARRIER b{};
    b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Transition.pResource = target;
    b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    b.Transition.StateBefore = D3D12_RESOURCE_STATE_PRESENT;
    b.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
    cl->ResourceBarrier(1, &b);
    D3D12_VIEWPORT vp{0.0f, 0.0f, tw, th, D3D12_MIN_DEPTH, D3D12_MAX_DEPTH};
    D3D12_RECT sc{0, 0, (LONG)td.Width, (LONG)td.Height};
    auto rtv = m.rtv_heap->GetCpuHandle(slot);
    cl->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
    cl->RSSetViewports(1, &vp);
    cl->RSSetScissorRects(1, &sc);
    const bool three_d = m.effect != nullptr && m.prim != nullptr;
    if (three_d) {
        // the panel's four corners in stage space, through this eye's view and projection (glm column-vector matrices have the
        // same memory layout as DirectXMath row-vector ones)
        ID3D12DescriptorHeap* heaps[] = {m.imgui_ctx.srv_heap->Heap(), m.states->Heap()};
        cl->SetDescriptorHeaps(2, heaps);
        DirectX::XMFLOAT4X4 vpm{};
        memcpy(&vpm, glm::value_ptr(view_proj), sizeof(vpm));
        m.effect->SetMatrices(DirectX::XMMatrixIdentity(), DirectX::XMMatrixIdentity(), DirectX::XMLoadFloat4x4(&vpm));
        m.effect->SetTexture(m.imgui_ctx.get_srv_gpu(), m.states->LinearClamp());
        m.effect->Apply(cl);
        const float u0f = (float)src.left / (float)rd.Width, u1f = (float)src.right / (float)rd.Width;
        const float v0f = (float)src.top / (float)rd.Height, v1f = (float)src.bottom / (float)rd.Height;
        auto vtx = [](const glm::vec3& p3, float u, float v) {
            return DirectX::VertexPositionTexture{DirectX::XMFLOAT3{p3.x, p3.y, p3.z}, DirectX::XMFLOAT2{u, v}};
        };
        const auto tl = vtx(center - right + up, u0f, v0f), tr = vtx(center + right + up, u1f, v0f);
        const auto br = vtx(center + right - up, u1f, v1f), bl = vtx(center - right - up, u0f, v1f);
        m.prim->Begin(cl);
        m.prim->DrawQuad(tl, tr, br, bl);
        m.prim->End();
    } else {
        ID3D12DescriptorHeap* heaps[] = {m.imgui_ctx.srv_heap->Heap()};
        cl->SetDescriptorHeaps(1, heaps);
        m.batch->SetViewport(vp);
        m.batch->Begin(cl, DirectX::DX12::SpriteSortMode::SpriteSortMode_Immediate);
        m.batch->Draw(m.imgui_ctx.get_srv_gpu(), DirectX::XMUINT2{(uint32_t)rd.Width, (uint32_t)rd.Height}, DirectX::XMFLOAT2{c.x, c.y}, &src,
            DirectX::Colors::White, roll, DirectX::XMFLOAT2{w * 0.5f, h * 0.5f}, DirectX::XMFLOAT2{dw / w, dh / h});
        m.batch->End();
    }
    b.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
    b.Transition.StateAfter = D3D12_RESOURCE_STATE_PRESENT;
    cl->ResourceBarrier(1, &b);
    m.cmds.has_commands = true;
    m.cmds.execute();
    static bool s_logged = false;
    if (!s_logged) {
        s_logged = true;
        spdlog::info("[SF6VR] PICTURE menu drawn into the eye images (Steady, {}): {:.0f}x{:.0f} px on screen, eye {}", m.effect != nullptr ? "3D" : "flat", dw, dh, eye);
    }
}

// SF6VR: menu quad, just before end_frame
static void sf6_update_menu_quad(runtimes::OpenXR* oxr) {
    auto& q = oxr->sf6_quads[0];
    auto& menu = sf6vr::Menu::get();
    const float w = menu.rect_w.load(), h = menu.rect_h.load();
    if (!menu.open.load() || menu.picture_steady.load() || w < 8.0f || h < 8.0f || !menu.anchors_set) {
        q.visible = false;
        return;
    }
    auto& rt = g_framework->get_rendertarget_d3d12();
    if (rt == nullptr) {
        q.visible = false;
        return;
    }
    const auto d = rt->GetDesc();
    D3D12_BOX box{};
    box.left = (UINT)(std::max)(0.0f, menu.rect_x.load());
    box.top = (UINT)(std::max)(0.0f, menu.rect_y.load());
    box.right = (UINT)(std::min)((float)d.Width, menu.rect_x.load() + w);
    box.bottom = (std::min)((UINT)d.Height, (UINT)(menu.rect_y.load() + h));
    box.front = 0;
    box.back = 1;
    if (!sf6_fill_quad(oxr, 0, rt.Get(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, box, 1024, 1024)) {
        q.visible = false;
        return;
    }
    const auto& s = menu.s;
    const auto p = sf6vr::Menu::panel_pose(menu.menu_anchor, s.menu_x, s.menu_y, s.menu_dist);
    q.pose = sf6_pose(p);
    const float width_m = 1.0f * s.menu_size; // 1 m wide at 100% (about 35 degrees at 1.6 m)
    q.size = {width_m, width_m * (float)q.used_height / (float)(std::max)(q.used_width, 1)};
    q.head_locked = false;
    q.visible = true;
    static bool s_logged = false;
    if (!s_logged) {
        s_logged = true;
        spdlog::info("[SF6VR] QUAD menu shown: {}x{} px, {:.2f} x {:.2f} m at ({:.2f}, {:.2f}, {:.2f}), quad layer", q.used_width, q.used_height,
            q.size.width, q.size.height, p.px, p.py, p.pz);
    }
}

namespace vrmod {
// SF6VR v1.0.3 lab timing (render thread, per eye): 0 whole on_frame, 1 start..eye copy (back buffer, scale, menu, lab), 2 GpuTime,
// 3 OpenXR swapchain copy, 4 right eye: xrWaitFrame/begin/end. Log PRESENTTIME every 5 s.
namespace sf6vr_prtime {
inline double sum[2][5]{};
inline uint64_t n[2]{};
inline std::chrono::steady_clock::time_point last_log{std::chrono::steady_clock::now()};
inline double ms(std::chrono::steady_clock::time_point t) { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count(); }
inline void maybe_log() {
    if (std::chrono::steady_clock::now() - last_log < std::chrono::seconds(5)) return;
    last_log = std::chrono::steady_clock::now();
    for (int e = 0; e < 2; ++e) {
        if (n[e] == 0) continue;
        const double k = 1.0 / (double)n[e];
        spdlog::info("[SF6LAB] PRESENTTIME {} eye x{}: total {:.3f} prep {:.3f} gputime {:.3f} xrcopy {:.3f} xrframe {:.3f} ms",
            e == 0 ? "left" : "right", n[e], sum[e][0] * k, sum[e][1] * k, sum[e][2] * k, sum[e][3] * k, sum[e][4] * k);
    }
    for (auto& a : sum) for (auto& v : a) v = 0.0;
    n[0] = n[1] = 0;
}
}

vr::EVRCompositorError D3D12Component::on_frame(VR* vr) {
    const auto pr_t0 = std::chrono::steady_clock::now();
    const int pr_eye = (vr->m_render_frame_count % 2 == vr->m_left_eye_interval) ? 0 : 1;
    ++sf6vr_prtime::n[pr_eye];
    struct PrTotal { std::chrono::steady_clock::time_point t; int e; ~PrTotal() { sf6vr_prtime::sum[e][0] += sf6vr_prtime::ms(t); sf6vr_prtime::maybe_log(); } } pr_total{pr_t0, pr_eye};
    if (m_openvr.left_eye_tex[0].texture == nullptr || m_force_reset) {
        setup();
    }

    auto& hook = g_framework->get_d3d12_hook();
    
    // get device
    auto device = hook->get_device();

    // get command queue
    auto command_queue = hook->get_command_queue();

    // get swapchain
    auto swapchain = hook->get_swap_chain();

    // get back buffer
    ComPtr<ID3D12Resource> backbuffer{};

    const auto backbuffer_index = swapchain->GetCurrentBackBufferIndex();

    if (FAILED(swapchain->GetBuffer(backbuffer_index, IID_PPV_ARGS(&backbuffer)))) {
        spdlog::error("[VR] Failed to get back buffer");
        return vr::VRCompositorError_None;
    }

    if (backbuffer == nullptr) {
        spdlog::error("[VR] Failed to get back buffer.");
        return vr::VRCompositorError_None;
    }

    if (!m_backbuffer_is_8bit) {
        auto command_list = m_backbuffer_copy.commands.cmd_list.Get();
        m_backbuffer_copy.commands.wait(INFINITE);

        // Copy current backbuffer into our copy so we can use it as an SRV.
        m_backbuffer_copy.commands.copy(backbuffer.Get(), m_backbuffer_copy.texture.Get(), D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_PRESENT);

        float clear_color[4]{0.0f, 0.0f, 0.0f, 0.0f};
        m_backbuffer_copy.commands.clear_rtv(m_converted_eye_tex, clear_color, D3D12_RESOURCE_STATE_PRESENT);

        // Convert the backbuffer to 8-bit.
        render_srv_to_rtv(command_list, m_backbuffer_copy, m_converted_eye_tex, D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);

        m_backbuffer_copy.commands.execute();
    }

    auto eye_texture = m_backbuffer_is_8bit ? backbuffer : m_converted_eye_tex.texture;

    // SF6VR build 5: when the game's picture is not the eye size (its config.ini was read with another size: a changed Resolution
    // or SteamVR resolution, or the first start), stretch it to the eye size instead of copying it 1:1. A 1:1 copy left the picture
    // small in a corner (RigA build 1) or cut off to the right and bottom (RigA build 4 snapshots, 4848x4216 into 4280x3724).
    {
        const auto bd = backbuffer->GetDesc();
        const uint32_t ew = vr->get_hmd_width(), eh = vr->get_hmd_height();
        static d3d12::TextureContext s_src{}, s_dst{};
        static ComPtr<ID3D12Resource> s_src_res{}, s_dst_res{};
        static d3d12::CommandContext s_cmds{};
        static bool s_cmds_ready = false;
        static uint64_t s_scaled = 0;
        if (ew > 0 && eh > 0 && (bd.Width != ew || bd.Height != eh) && vr->get_runtime()->is_openxr()) {
            if (s_src_res == nullptr || s_src_res->GetDesc().Width != bd.Width || s_src_res->GetDesc().Height != bd.Height || s_src_res->GetDesc().Format != bd.Format ||
                s_dst_res == nullptr || s_dst_res->GetDesc().Width != ew || s_dst_res->GetDesc().Height != eh) {
                D3D12_HEAP_PROPERTIES hp{};
                hp.Type = D3D12_HEAP_TYPE_DEFAULT;
                auto sd = bd;
                sd.Flags |= D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
                sd.Flags &= ~D3D12_RESOURCE_FLAG_DENY_SHADER_RESOURCE;
                auto dd = sd;
                dd.Width = ew;
                dd.Height = eh;
                dd.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
                s_src_res.Reset();
                s_dst_res.Reset();
                if (FAILED(device->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &sd, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, nullptr, IID_PPV_ARGS(&s_src_res))) ||
                    FAILED(device->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &dd, D3D12_RESOURCE_STATE_PRESENT, nullptr, IID_PPV_ARGS(&s_dst_res))) ||
                    !s_src.setup(device, s_src_res.Get(), std::nullopt, std::nullopt, L"SF6VR scale source") ||
                    !s_dst.setup(device, s_dst_res.Get(), std::nullopt, std::nullopt, L"SF6VR scaled eye")) {
                    spdlog::error("[SF6VR] EYESIZE could not make the scaling textures: the picture is copied 1:1");
                    s_src_res.Reset();
                    s_dst_res.Reset();
                } else {
                    spdlog::info("[SF6VR] EYESIZE the game's picture {}x{} is stretched to the eye size {}x{} (restart the game for full sharpness)",
                        bd.Width, bd.Height, ew, eh);
                }
                if (!s_cmds_ready) {
                    s_cmds_ready = s_cmds.setup(L"SF6VR scale");
                }
            }
            if (s_src_res != nullptr && s_dst_res != nullptr && s_cmds_ready && m_sprite_batch != nullptr) {
                s_cmds.wait(INFINITE);
                s_cmds.copy(eye_texture.Get(), s_src_res.Get(), D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
                render_srv_to_rtv(s_cmds.cmd_list.Get(), s_src, s_dst, D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_PRESENT);
                s_cmds.has_commands = true;
                s_cmds.execute();
                eye_texture = s_dst_res;
                ++s_scaled;
            }
        }
    }

    auto runtime = vr->get_runtime();
    const auto frame_count = vr->m_render_frame_count;

    if (runtime->is_openxr() && vr->m_openxr->ready()) {
        sf6_paste_menu(vr->m_openxr.get(), eye_texture.Get(), frame_count % 2 == vr->m_left_eye_interval ? 0 : 1); // SF6VR, Virtual Desktop only
    }

    // SF6VR lab: which game tick each eye came from, and a both-eye snapshot on request.
    {
        auto& lab = sf6lab::Lab::get();
        const bool left = frame_count % 2 == vr->m_left_eye_interval;
        const auto tick = lab.render_tick[frame_count % lab.render_tick.size()].load();
        lab.tr('P', frame_count, tick);
        sf6vr_prtime::sum[pr_eye][1] += sf6vr_prtime::ms(pr_t0);
        const auto gt0 = std::chrono::steady_clock::now();
        sf6vr::GpuTime::get().on_present(device, command_queue, !left);
        sf6vr_prtime::sum[pr_eye][2] += sf6vr_prtime::ms(gt0);
        ++lab.presents;

        if (left) {
            lab.left_eye_tick = tick;
            ++lab.pairs;
        } else if (tick != lab.left_eye_tick) {
            ++lab.eye_mismatch;
        }

        static std::array<ComPtr<ID3D12Resource>, 2> snap_tex{};
        static d3d12::CommandContext snap_cmds{};
        static bool snap_cmds_ready = false;
        const auto st = lab.snap_state.load();

        if ((st == 1 && left) || (st == 2 && !left)) {
            const int ei = left ? 0 : 1;
            const auto bb_desc = eye_texture->GetDesc();

            if (!snap_cmds_ready) {
                snap_cmds_ready = snap_cmds.setup(L"SF6VR snapshot");
            }

            auto& tex = snap_tex[ei];
            if (tex == nullptr || tex->GetDesc().Width != bb_desc.Width || tex->GetDesc().Height != bb_desc.Height || tex->GetDesc().Format != bb_desc.Format) {
                tex.Reset();
                D3D12_RESOURCE_DESC d = bb_desc;
                d.Flags = D3D12_RESOURCE_FLAG_NONE;
                D3D12_HEAP_PROPERTIES hp{};
                hp.Type = D3D12_HEAP_TYPE_DEFAULT;
                if (FAILED(device->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_COMMON, nullptr, IID_PPV_ARGS(&tex)))) {
                    spdlog::error("[SF6LAB] snapshot: could not create the copy texture");
                    tex.Reset();
                }
            }

            if (tex != nullptr && snap_cmds_ready) {
                snap_cmds.wait(INFINITE);
                snap_cmds.copy(eye_texture.Get(), tex.Get(), D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_COMMON);
                snap_cmds.execute();
                snap_cmds.wait(INFINITE);
            }

            lab.snap_tick[ei] = tick;
            lab.snap_state = left ? 2 : 3;

            if (!left) {
                CoInitializeEx(nullptr, COINIT_MULTITHREADED);
                const auto dir = sf6lab::Lab::data_dir() / "snapshots";
                std::error_code ec{};
                std::filesystem::create_directories(dir, ec);

                for (int i = 0; i < 2; ++i) {
                    if (snap_tex[i] == nullptr) {
                        continue;
                    }
                    const auto png = dir / (lab.snap_stem + (i == 0 ? "_left.png" : "_right.png"));
                    const auto hr = DirectX::SaveWICTextureToFile(command_queue, snap_tex[i].Get(), GUID_ContainerFormatPng, png.wstring().c_str(),
                        D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_STATE_COMMON, &GUID_WICPixelFormat24bppBGR);
                    spdlog::info("[SF6LAB] snapshot {} {} (game tick {}, {} x {})", SUCCEEDED(hr) ? "saved" : "FAILED", png.string(),
                        lab.snap_tick[i], snap_tex[i]->GetDesc().Width, snap_tex[i]->GetDesc().Height);
                    const auto jpg = dir / (lab.snap_stem + (i == 0 ? "_left.jpg" : "_right.jpg"));
                    const auto jhr = DirectX::SaveWICTextureToFile(command_queue, snap_tex[i].Get(), GUID_ContainerFormatJpeg, jpg.wstring().c_str(),
                        D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_STATE_COMMON, &GUID_WICPixelFormat24bppBGR);
                    spdlog::info("[SF6VR] SNAPSHOT {} {}", SUCCEEDED(jhr) ? "saved" : "FAILED", jpg.string());
                }
                // the ImGui target too (the mod menu's source), when the menu is open
                if (sf6vr::Menu::get().open.load()) {
                    auto& rt = g_framework->get_rendertarget_d3d12();
                    if (rt != nullptr) {
                        const auto png = dir / (lab.snap_stem + "_menu.png");
                        const auto hr = DirectX::SaveWICTextureToFile(command_queue, rt.Get(), GUID_ContainerFormatPng, png.wstring().c_str(),
                            D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, &GUID_WICPixelFormat32bppBGRA);
                        spdlog::info("[SF6LAB] snapshot {} {}", SUCCEEDED(hr) ? "saved" : "FAILED", png.string());
                    }
                }
                lab.snap_state = 0;
            }
        }
    }

    const auto xc0 = std::chrono::steady_clock::now();
    // If m_frame_count is even, we're rendering the left eye.
    if (frame_count % 2 == vr->m_left_eye_interval) {
        // OpenXR texture
        if (runtime->is_openxr() && vr->m_openxr->ready()) {
            m_openxr.copy(0, eye_texture.Get());
        }

        // OpenVR texture
        // Copy the back buffer to the left eye texture (m_left_eye_tex0 holds the intermediate frame).
        if (runtime->is_openvr()) {
            m_openvr.copy_left(eye_texture.Get());

            vr::D3D12TextureData_t left {
                m_openvr.get_left().texture.Get(),
                command_queue,
                0
            };
            
            vr::Texture_t left_eye{(void*)&left, vr::TextureType_DirectX12, vr::ColorSpace_Auto};

            auto e = vr::VRCompositor()->Submit(vr::Eye_Left, &left_eye, &vr->m_left_bounds);

            if (e != vr::VRCompositorError_None) {
                spdlog::error("[VR] VRCompositor failed to submit left eye: {}", (int)e);
                return e;
            }
        }
    } else {
        // OpenXR texture
        if (runtime->is_openxr() && vr->m_openxr->ready()) {
            m_openxr.copy(1, eye_texture.Get());
        }

        // OpenVR texture
        // Copy the back buffer to the right eye texture.
        if (runtime->is_openvr()) {
            m_openvr.copy_right(eye_texture.Get());

            vr::D3D12TextureData_t right {
                m_openvr.get_right().texture.Get(),
                command_queue,
                0
            };

            vr::Texture_t right_eye{(void*)&right, vr::TextureType_DirectX12, vr::ColorSpace_Auto};

            auto e = vr::VRCompositor()->Submit(vr::Eye_Right, &right_eye, &vr->m_right_bounds);

            if (e != vr::VRCompositorError_None) {
                spdlog::error("[VR] VRCompositor failed to submit right eye: {}", (int)e);
                return e;
            } else {
                vr->m_submitted = true;
            }

            ++m_openvr.texture_counter;
        }
    }

    sf6vr_prtime::sum[pr_eye][3] += sf6vr_prtime::ms(xc0);
    vr::EVRCompositorError e = vr::EVRCompositorError::VRCompositorError_None;
    const auto xf0 = std::chrono::steady_clock::now();
    struct PrFrame { std::chrono::steady_clock::time_point t; int e; ~PrFrame() { sf6vr_prtime::sum[e][4] += sf6vr_prtime::ms(t); } } pr_frame{xf0, pr_eye};

    if (frame_count % 2 == vr->m_right_eye_interval) {
        ////////////////////////////////////////////////////////////////////////////////
        // OpenXR start ////////////////////////////////////////////////////////////////
        ////////////////////////////////////////////////////////////////////////////////
        if (runtime->ready() && runtime->get_synchronize_stage() == VRRuntime::SynchronizeStage::VERY_LATE) {
            runtime->synchronize_frame();

            if (!runtime->got_first_poses) {
                runtime->update_poses();
            }
        }

        if (runtime->is_openxr() && vr->m_openxr->ready()) {
            if (runtime->get_synchronize_stage() == VRRuntime::SynchronizeStage::VERY_LATE || !vr->m_openxr->frame_began) {
                vr->m_openxr->begin_frame();
            }

            sf6_update_menu_quad(vr->m_openxr.get()); // SF6VR

            auto result = vr->m_openxr->end_frame();

            if (result == XR_ERROR_LAYER_INVALID) {
                spdlog::info("[VR] Attempting to correct invalid layer");

                m_openxr.wait_for_all_copies();

                spdlog::info("[VR] Calling xrEndFrame again");
                result = vr->m_openxr->end_frame();
            }

            vr->m_openxr->needs_pose_update = true;
            vr->m_submitted = result == XR_SUCCESS;
        }

        ////////////////////////////////////////////////////////////////////////////////
        // OpenVR start ////////////////////////////////////////////////////////////////
        ////////////////////////////////////////////////////////////////////////////////
        if (runtime->is_openvr()) {
            if (runtime->needs_pose_update) {
                vr->m_submitted = false;
                spdlog::info("[VR] Runtime needed pose update inside present (frame {})", vr->m_frame_count);
                return vr::VRCompositorError_None;
            }

            //++m_openvr.texture_counter;
        }

        // Allows the desktop window to be recorded.
        if (vr->m_desktop_fix->value()) {
            if (runtime->ready() && m_prev_backbuffer != backbuffer && m_prev_backbuffer != nullptr) {
                auto& copier = m_generic_copiers[frame_count % m_generic_copiers.size()];
                copier.wait(INFINITE);
                copier.copy(m_prev_backbuffer.Get(), backbuffer.Get(), D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_PRESENT);
                copier.execute();
            }
        }
    }

    m_prev_backbuffer = backbuffer;

    return e;
}

void D3D12Component::on_post_present(VR* vr) {
}

void D3D12Component::on_reset(VR* vr) {
    auto runtime = vr->get_runtime();

    for (auto& ctx : m_openvr.left_eye_tex) {
        ctx.reset();
    }

    for (auto& ctx : m_openvr.right_eye_tex) {
        ctx.reset();
    }

    for (auto& copier : m_generic_copiers) {
        copier.reset();
    }
    
    m_prev_backbuffer.Reset();
    m_backbuffer_copy.reset();
    m_converted_eye_tex.reset();

    if (runtime->is_openxr() && runtime->loaded) {
        if (m_openxr.last_resolution[0] != vr->get_hmd_width() || m_openxr.last_resolution[1] != vr->get_hmd_height()) {
            m_openxr.create_swapchains();
        }

        // end the frame before something terrible happens
        //vr->m_openxr.synchronize_frame();
        //vr->m_openxr.begin_frame();
        //vr->m_openxr.end_frame();
    }

    m_openvr.texture_counter = 0;
}

void D3D12Component::setup() {
    spdlog::info("[VR] Setting up d3d12 textures...");
    
    m_prev_backbuffer.Reset();

    auto& hook = g_framework->get_d3d12_hook();

    auto device = hook->get_device();
    auto swapchain = hook->get_swap_chain();

    ComPtr<ID3D12Resource> backbuffer{};

    if (FAILED(swapchain->GetBuffer(0, IID_PPV_ARGS(&backbuffer)))) {
        spdlog::error("[VR] Failed to get back buffer.");
        return;
    }

    const auto backbuffer_desc = backbuffer->GetDesc();

    m_backbuffer_is_8bit = backbuffer_desc.Format == DXGI_FORMAT_R8G8B8A8_UNORM;

    auto backbuffer_srv_desc = backbuffer_desc;
    backbuffer_srv_desc.Flags |= D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
    backbuffer_srv_desc.Flags &= ~D3D12_RESOURCE_FLAG_DENY_SHADER_RESOURCE;

    D3D12_HEAP_PROPERTIES heap_props{};
    heap_props.Type = D3D12_HEAP_TYPE_DEFAULT;
    heap_props.CPUPageProperty = D3D12_CPU_PAGE_PROPERTY_UNKNOWN;
    heap_props.MemoryPoolPreference = D3D12_MEMORY_POOL_UNKNOWN;

    // Create copy of backbuffer to use as SRV to convert from HDR to 8bit
    if (!m_backbuffer_is_8bit) {
        ComPtr<ID3D12Resource> backbuffer_copy{};
        if (FAILED(device->CreateCommittedResource(&heap_props, D3D12_HEAP_FLAG_NONE, &backbuffer_srv_desc, D3D12_RESOURCE_STATE_PRESENT, nullptr,
                IID_PPV_ARGS(backbuffer_copy.GetAddressOf())))) {
            spdlog::error("[VR] Failed to create backbuffer copy.");
            return;
        }

        if (!m_backbuffer_copy.setup(device, backbuffer_copy.Get(), std::nullopt, std::nullopt)) {
            spdlog::error("[VR] Error setting up backbuffer copy texture RTV/SRV.");
        }
    }

    auto rt_desc = backbuffer_desc;

    rt_desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    rt_desc.Flags |= D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
    rt_desc.Flags &= ~D3D12_RESOURCE_FLAG_DENY_SHADER_RESOURCE;

    spdlog::info("[VR] D3D12 Backbuffer width: {}, height: {}", backbuffer_desc.Width, backbuffer_desc.Height);

    // Create converted eye texture
    if (!m_backbuffer_is_8bit) {
        ComPtr<ID3D12Resource> eye_tex{};
        if (FAILED(device->CreateCommittedResource(&heap_props, D3D12_HEAP_FLAG_NONE, &rt_desc, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, nullptr,
                IID_PPV_ARGS(eye_tex.GetAddressOf())))) {
            spdlog::error("[VR] Failed to create converted eye texture.");
            return;
        }

        if (!m_converted_eye_tex.setup(device, eye_tex.Get(), std::nullopt, std::nullopt)) {
            spdlog::error("[VR] Error setting up converted eye texture RTV/SRV.");
        }
    }

    for (auto& ctx : m_openvr.left_eye_tex) {
        ComPtr<ID3D12Resource> left_eye_tex{};
        if (FAILED(device->CreateCommittedResource(&heap_props, D3D12_HEAP_FLAG_NONE, &rt_desc, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, nullptr,
                IID_PPV_ARGS(left_eye_tex.GetAddressOf())))) {
            spdlog::error("[VR] Failed to create left eye texture.");
            return;
        }

        left_eye_tex->SetName(L"OpenVR Left Eye Texture");
        if (!ctx.setup(device, left_eye_tex.Get(), std::nullopt, std::nullopt)) {
            spdlog::error("[VR] Error setting up left eye texture RTV/SRV.");
        }
    }
 
    for (auto& ctx : m_openvr.right_eye_tex) {
        ComPtr<ID3D12Resource> right_eye_tex{};
        if (FAILED(device->CreateCommittedResource(&heap_props, D3D12_HEAP_FLAG_NONE, &rt_desc, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, nullptr,
                IID_PPV_ARGS(right_eye_tex.GetAddressOf())))) {
            spdlog::error("[VR] Failed to create right eye texture.");
            return;
        }

        right_eye_tex->SetName(L"OpenVR Right Eye Texture");
        if (!ctx.setup(device, right_eye_tex.Get(), std::nullopt, std::nullopt)) {
            spdlog::error("[VR] Error setting up right eye texture RTV/SRV.");
        }
    }

    for (auto& copier : m_generic_copiers) {
        copier.setup();
    }

    setup_sprite_batch_pso(rt_desc.Format);

    m_backbuffer_size[0] = rt_desc.Width;
    m_backbuffer_size[1] = rt_desc.Height;

    spdlog::info("[VR] d3d12 textures have been setup");
    m_force_reset = false;
}

void D3D12Component::setup_sprite_batch_pso(DXGI_FORMAT output_format) {
    spdlog::info("[D3D12] Setting up sprite batch PSO");

    auto& hook = g_framework->get_d3d12_hook();

    auto device = hook->get_device();
    auto command_queue = hook->get_command_queue();
    auto swapchain = hook->get_swap_chain();

    DirectX::ResourceUploadBatch upload{ device };
    upload.Begin();

    DirectX::RenderTargetState output_state{output_format, DXGI_FORMAT_UNKNOWN};
    DirectX::SpriteBatchPipelineStateDescription pd{output_state};

    m_sprite_batch = std::make_unique<DirectX::DX12::SpriteBatch>(device, upload, pd);

    auto result = upload.End(command_queue);
    result.wait();

    spdlog::info("[D3D12] Sprite batch PSO setup complete");
}

void D3D12Component::render_srv_to_rtv(ID3D12GraphicsCommandList* command_list, const d3d12::TextureContext& src, const d3d12::TextureContext& dst, D3D12_RESOURCE_STATES src_state, D3D12_RESOURCE_STATES dst_state) {
    const auto dst_desc = dst.texture->GetDesc();
    const auto src_desc = src.texture->GetDesc();
    
    auto& batch = m_sprite_batch;

    D3D12_VIEWPORT viewport{};
    viewport.Width = (float)dst_desc.Width;
    viewport.Height = (float)dst_desc.Height;
    viewport.MinDepth = D3D12_MIN_DEPTH;
    viewport.MaxDepth = D3D12_MAX_DEPTH;
    
    batch->SetViewport(viewport);

    D3D12_RECT scissor_rect{};
    scissor_rect.left = 0;
    scissor_rect.top = 0;
    scissor_rect.right = (LONG)dst_desc.Width;
    scissor_rect.bottom = (LONG)dst_desc.Height;

    // Transition dst to D3D12_RESOURCE_STATE_RENDER_TARGET
    D3D12_RESOURCE_BARRIER barrier{};
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Transition.pResource = dst.texture.Get();

    if (dst_state != D3D12_RESOURCE_STATE_RENDER_TARGET) {
        barrier.Transition.StateBefore = src_state;
        barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
        barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        command_list->ResourceBarrier(1, &barrier);
    }

    // Set RTV to backbuffer
    D3D12_CPU_DESCRIPTOR_HANDLE rtv_heaps[] = { dst.get_rtv() };
    command_list->OMSetRenderTargets(1, rtv_heaps, FALSE, nullptr);

    // Setup viewport and scissor rects
    command_list->RSSetViewports(1, &viewport);
    command_list->RSSetScissorRects(1, &scissor_rect);

    batch->Begin(command_list, DirectX::DX12::SpriteSortMode::SpriteSortMode_Immediate);

    RECT dest_rect{ 0, 0, (LONG)dst_desc.Width, (LONG)dst_desc.Height };

    // Set descriptor heaps
    ID3D12DescriptorHeap* game_heaps[] = { src.srv_heap->Heap() };
    command_list->SetDescriptorHeaps(1, game_heaps);

    batch->Draw(src.get_srv_gpu(), 
        DirectX::XMUINT2{ (uint32_t)src_desc.Width, (uint32_t)src_desc.Height },
        dest_rect,
        DirectX::Colors::White);

    batch->End();

    // Transition dst to dst_state
    if (dst_state != D3D12_RESOURCE_STATE_RENDER_TARGET) {
        barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
        barrier.Transition.StateAfter = dst_state;
        command_list->ResourceBarrier(1, &barrier);
    }
}

void D3D12Component::OpenXR::initialize(XrSessionCreateInfo& session_info) {
    std::scoped_lock _{this->mtx};

	auto& hook = g_framework->get_d3d12_hook();

    auto device = hook->get_device();
    auto command_queue = hook->get_command_queue();

    this->binding.device = device;
    this->binding.queue = command_queue;

    spdlog::info("[VR] Searching for xrGetD3D12GraphicsRequirementsKHR...");
    PFN_xrGetD3D12GraphicsRequirementsKHR fn = nullptr;
    xrGetInstanceProcAddr(VR::get()->m_openxr->instance, "xrGetD3D12GraphicsRequirementsKHR", (PFN_xrVoidFunction*)(&fn));

    XrGraphicsRequirementsD3D12KHR gr{XR_TYPE_GRAPHICS_REQUIREMENTS_D3D12_KHR};
    gr.adapterLuid = device->GetAdapterLuid();
    gr.minFeatureLevel = D3D_FEATURE_LEVEL_11_0;

    spdlog::info("[VR] Calling xrGetD3D12GraphicsRequirementsKHR");
    fn(VR::get()->m_openxr->instance, VR::get()->m_openxr->system, &gr);

    session_info.next = &this->binding;
}

std::optional<std::string> D3D12Component::OpenXR::create_swapchains() {
    std::scoped_lock _{this->mtx};

    spdlog::info("[VR] Creating OpenXR swapchains for D3D12");

    this->destroy_swapchains();
    
    auto& hook = g_framework->get_d3d12_hook();
    auto device = hook->get_device();
    auto swapchain = hook->get_swap_chain();

    ComPtr<ID3D12Resource> backbuffer{};

    // Get the existing backbuffer
    // so we can get the format and stuff.
    if (FAILED(swapchain->GetBuffer(0, IID_PPV_ARGS(&backbuffer)))) {
        spdlog::error("[VR] Failed to get back buffer.");
        return "Failed to get back buffer.";
    }

    D3D12_HEAP_PROPERTIES heap_props{};
    heap_props.Type = D3D12_HEAP_TYPE_DEFAULT;
    heap_props.CPUPageProperty = D3D12_CPU_PAGE_PROPERTY_UNKNOWN;
    heap_props.MemoryPoolPreference = D3D12_MEMORY_POOL_UNKNOWN;

    auto backbuffer_desc = backbuffer->GetDesc();
    auto& vr = VR::get();
    auto& openxr = vr->m_openxr;

    this->contexts.clear();
    this->contexts.resize(openxr->views.size());
    
    for (auto i = 0; i < openxr->views.size(); ++i) {
        spdlog::info("[VR] Creating swapchain for eye {}", i);
        spdlog::info("[VR] Width: {}", vr->get_hmd_width());
        spdlog::info("[VR] Height: {}", vr->get_hmd_height());

        backbuffer_desc.Width = vr->get_hmd_width();
        backbuffer_desc.Height = vr->get_hmd_height();
        backbuffer_desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;

        // Create the swapchain.
        XrSwapchainCreateInfo swapchain_create_info{XR_TYPE_SWAPCHAIN_CREATE_INFO};
        swapchain_create_info.arraySize = 1;
        swapchain_create_info.format = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
        swapchain_create_info.width = backbuffer_desc.Width;
        swapchain_create_info.height = backbuffer_desc.Height;
        swapchain_create_info.mipCount = 1;
        swapchain_create_info.faceCount = 1;
        swapchain_create_info.sampleCount = backbuffer_desc.SampleDesc.Count;
        swapchain_create_info.usageFlags = XR_SWAPCHAIN_USAGE_SAMPLED_BIT | XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_TRANSFER_DST_BIT;

        runtimes::OpenXR::Swapchain swapchain{};
        swapchain.width = swapchain_create_info.width;
        swapchain.height = swapchain_create_info.height;

        if (xrCreateSwapchain(openxr->session, &swapchain_create_info, &swapchain.handle) != XR_SUCCESS) {
            spdlog::error("[VR] D3D12: Failed to create swapchain.");
            return "Failed to create swapchain.";
        }

        vr->m_openxr->swapchains.push_back(swapchain);

        uint32_t image_count{};
        auto result = xrEnumerateSwapchainImages(swapchain.handle, 0, &image_count, nullptr);

        if (result != XR_SUCCESS) {
            spdlog::error("[VR] Failed to enumerate swapchain images.");
            return "Failed to enumerate swapchain images.";
        }

        spdlog::info("[VR] Runtime wants {} images for swapchain {}", image_count, i);

        auto& ctx = this->contexts[i];

        ctx.textures.clear();
        ctx.textures.resize(image_count);
        ctx.texture_contexts.clear();
        ctx.texture_contexts.resize(image_count);

        for (uint32_t j = 0; j < image_count; ++j) {
            ctx.textures[j] = {XR_TYPE_SWAPCHAIN_IMAGE_D3D12_KHR};
            ctx.texture_contexts[j] = std::make_unique<d3d12::TextureContext>();
            ctx.texture_contexts[j]->commands.setup((std::wstring{L"OpenXR Commands "} + std::to_wstring(i) + L" " + std::to_wstring(j)).c_str());
        }

        result = xrEnumerateSwapchainImages(swapchain.handle, image_count, &image_count, (XrSwapchainImageBaseHeader*)&ctx.textures[0]);

        if (result != XR_SUCCESS) {
            spdlog::error("[VR] Failed to enumerate swapchain images after texture creation.");
            return "Failed to enumerate swapchain images after texture creation.";
        }
    }

    this->last_resolution = {vr->get_hmd_width(), vr->get_hmd_height()};

    return std::nullopt;
}

void D3D12Component::OpenXR::destroy_swapchains() {
    std::scoped_lock _{this->mtx};

	if (this->contexts.empty()) {
        return;
    }

    spdlog::info("[VR] Destroying swapchains.");

    for (auto i = 0; i < this->contexts.size(); ++i) {
        auto& ctx = this->contexts[i];
        ctx.texture_contexts.clear();

        auto result = xrDestroySwapchain(VR::get()->m_openxr->swapchains[i].handle);

        if (result != XR_SUCCESS) {
            spdlog::error("[VR] Failed to destroy swapchain {}.", i);
        } else {
            spdlog::info("[VR] Destroyed swapchain {}.", i);
        }

        ctx.textures.clear();
    }

    this->contexts.clear();
    VR::get()->m_openxr->swapchains.clear();
}

void D3D12Component::OpenXR::copy(uint32_t swapchain_idx, ID3D12Resource* resource) {
    std::scoped_lock _{this->mtx};

    auto& vr = VR::get();

    if (vr->m_openxr->frame_state.shouldRender != XR_TRUE) {
        return;
    }

    if (!vr->m_openxr->frame_began) {
        if (vr->m_openxr->get_synchronize_stage() != VRRuntime::SynchronizeStage::VERY_LATE) {
            spdlog::error("[VR] OpenXR: Frame not begun when trying to copy.");
            return;
        }
    }

    if (this->contexts[swapchain_idx].num_textures_acquired > 0) {
        spdlog::info("[VR] Already acquired textures for swapchain {}?", swapchain_idx);
    }

    const auto& swapchain = vr->m_openxr->swapchains[swapchain_idx];
    auto& ctx = this->contexts[swapchain_idx];

    XrSwapchainImageAcquireInfo acquire_info{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};

    uint32_t texture_index{};
    auto result = xrAcquireSwapchainImage(swapchain.handle, &acquire_info, &texture_index);

    if (result == XR_ERROR_RUNTIME_FAILURE) {
        spdlog::error("[VR] xrAcquireSwapchainImage failed: {}", vr->m_openxr->get_result_string(result));
        spdlog::info("[VR] Attempting to correct...");

        for (auto& texture_ctx : ctx.texture_contexts) {
            texture_ctx->commands.reset();
        }

        texture_index = 0;
        result = xrAcquireSwapchainImage(swapchain.handle, &acquire_info, &texture_index);
    }


    if (result != XR_SUCCESS) {
        spdlog::error("[VR] xrAcquireSwapchainImage failed: {}", vr->m_openxr->get_result_string(result));
    } else {
        ctx.num_textures_acquired++;

        XrSwapchainImageWaitInfo wait_info{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};
        //wait_info.timeout = std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::seconds(1)).count();
        wait_info.timeout = XR_INFINITE_DURATION;
        result = xrWaitSwapchainImage(swapchain.handle, &wait_info);

        if (result != XR_SUCCESS) {
            spdlog::error("[VR] xrWaitSwapchainImage failed: {}", vr->m_openxr->get_result_string(result));
        } else {
            auto& texture_ctx = ctx.texture_contexts[texture_index];
            texture_ctx->commands.wait(INFINITE);
            texture_ctx->commands.copy(
                resource, 
                ctx.textures[texture_index].texture, 
                D3D12_RESOURCE_STATE_PRESENT, 
                D3D12_RESOURCE_STATE_RENDER_TARGET);
            texture_ctx->commands.execute();

            XrSwapchainImageReleaseInfo release_info{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
            auto result = xrReleaseSwapchainImage(swapchain.handle, &release_info);

            // SteamVR shenanigans.
            if (result == XR_ERROR_RUNTIME_FAILURE) {
                spdlog::error("[VR] xrReleaseSwapchainImage failed: {}", vr->m_openxr->get_result_string(result));
                spdlog::info("[VR] Attempting to correct...");

                result = xrWaitSwapchainImage(swapchain.handle, &wait_info);

                if (result != XR_SUCCESS) {
                    spdlog::error("[VR] xrWaitSwapchainImage failed: {}", vr->m_openxr->get_result_string(result));
                }

                for (auto& texture_ctx : ctx.texture_contexts) {
                    texture_ctx->commands.wait(INFINITE);
                }

                result = xrReleaseSwapchainImage(swapchain.handle, &release_info);
            }

            if (result != XR_SUCCESS) {
                spdlog::error("[VR] xrReleaseSwapchainImage failed: {}", vr->m_openxr->get_result_string(result));
                return;
            }

            ctx.num_textures_acquired--;
        }
    }
}
} // namespace vrmod
