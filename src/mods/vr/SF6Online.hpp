#pragma once

// SF6VR online block (build 1, Steve 2026-11-25: offline single player only, the mod itself keeps the game offline).
// Found 2026-11-26 on 1.0.0.34 (RE_NOTES): pressing a button at the title runs app.bLoginFlow.startLogin ->
// app.LoginManager.RequestLogin -> StartInitialize -> StartContext (first contact with Capcom's servers) -> StartRebeFirstAuth
// -> StartRebeAccountConfirm (the "Confirming your CAPCOM ID" dialog). Its "Don't use CAPCOM ID and play offline" button runs
// LoginManager.<StartRebeAccountConfirm>b__178_1 (then Disconnect and the offline main menu).
// The mod skips StartContext and calls that offline method itself: no dialog, no server contact. The later network steps are
// skipped too in case anything reaches them. Every block is logged.

#include <atomic>
#include <string>
#include <vector>

#include <spdlog/spdlog.h>

#include "HookManager.hpp"
#include "sdk/RETypeDB.hpp"

namespace sf6vr {
struct Online {
    static Online& get() {
        static Online o{};
        return o;
    }

    bool installed{false};
    std::atomic<uint32_t> blocks{0};
    sdk::REMethodDefinition* offline_fn{nullptr};

    void install() {
        if (installed) {
            return;
        }
        installed = true;

        auto t = sdk::find_type_definition("app.LoginManager");
        if (t == nullptr) {
            spdlog::error("[SF6VR] ONLINE app.LoginManager not found: online block NOT active");
            return;
        }
        offline_fn = t->get_method("<StartRebeAccountConfirm>b__178_1");
        spdlog::info("[SF6VR] ONLINE offline method {}", offline_fn != nullptr ? "found" : "NOT found (StartContext is still blocked)");

        hook(t, "StartContext", true);
        for (auto name : {"StartRebeFirstAuth", "StartRebeAccountConfirm", "StartRebeCheckAuth", "StartLogin", "StartConnect", "StartRegister", "StartPatchCheck", "StartSyncCross"}) {
            hook(t, name, false);
        }
    }

    void hook(sdk::RETypeDefinition* t, const char* name, bool go_offline) {
        auto m = t->get_method(name);
        if (m == nullptr) {
            spdlog::error("[SF6VR] ONLINE app.LoginManager.{} not found, not blocked", name);
            return;
        }
        const std::string n{name};
        g_hookman.add(m,
            [this, n, go_offline](std::vector<uintptr_t>& args, std::vector<sdk::RETypeDefinition*>&, uintptr_t) {
                const auto count = ++blocks;
                spdlog::info("[SF6VR] ONLINE blocked app.LoginManager.{} (block {}){}", n, count, go_offline ? ": taking the offline path" : "");
                if (go_offline && offline_fn != nullptr && args.size() >= 2 && args[1] != 0) {
                    offline_fn->call<void*>(sdk::get_thread_context(), (void*)args[1]);
                    spdlog::info("[SF6VR] ONLINE offline path done (same as the dialog's \"Don't use CAPCOM ID and play offline\")");
                }
                return HookManager::PreHookResult::SKIP_ORIGINAL;
            },
            [](uintptr_t&, sdk::RETypeDefinition*, uintptr_t) {});
        spdlog::info("[SF6VR] ONLINE hooked app.LoginManager.{}", name);
    }
};
}
