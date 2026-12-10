#pragma once

// SF6VR build 24: keyboard reaching the game while VR runs (games\SF6VR\notes\keyboard_vr.md).
// REFramework's own desktop menu cannot be seen or used in the headset, so while VR runs it never takes keyboard messages
// (REFramework::on_message). Counters for the lab: keyboard messages passed to the game and dropped by REFramework's menu.

#include <atomic>
#include <cstdint>

namespace sf6vr::keys {
inline std::atomic<bool> guard{true};      // lab "fwkeys 0" turns the build 24 guard off (control)
inline std::atomic<int> cmd_fwmenu{-1};
inline std::atomic<int> cmd_rawkbd{-1};     // lab "rawkbd f": register raw input keyboard to the game window with flags f (hex)
inline std::atomic<bool> rawfix{false};
inline std::atomic<bool> keep_active{true}; // lab "keepactive 0|1": keep via.Application Active on in VR while the game window is in front
inline std::atomic<uint64_t> act_on{0}, act_off{0}, actapp_on{0}, actapp_off{0}, setfocus{0}, killfocus{0}, ncact_on{0}, ncact_off{0}, msgs{0};
inline std::atomic<bool> lab{false}; // v1.0.3: true only with sf6vr_lab_enable.txt (RigB); the ACTPROBE/KEYPROBE lines log only then
inline std::atomic<bool> noinactive{false}; // lab "noinactive 0|1": keep WM_ACTIVATE inactive, WM_ACTIVATEAPP false and WM_KILLFOCUS from the game    // lab "rawfix 0|1": keep the raw input keyboard on the game window while VR runs    // lab "fwmenu 0|1" closes or opens REFramework's own menu
inline std::atomic<uint64_t> passed{0}, dropped{0}, chars_passed{0}, chars_dropped{0}, guarded{0};
// probe: how the game reads the keyboard
inline std::atomic<uint64_t> di_calls{0}, di_nonzero{0}, di_blocked{0}, di_other_calls{0}, raw_kbd{0}, raw_kbd_sink{0}, raw_mouse{0};
}
