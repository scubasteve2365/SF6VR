#pragma once

// SF6VR build 24: keyboard reaching the game while VR runs (games\SF6VR\notes\keyboard_vr.md).
// REFramework's own desktop menu cannot be seen or used in the headset, so while VR runs it never takes keyboard messages
// (REFramework::on_message). Counters for the lab: keyboard messages passed to the game and dropped by REFramework's menu.

#include <atomic>
#include <cstdint>

namespace sf6vr::keys {
inline std::atomic<bool> guard{true};      // lab "fwkeys 0" turns the build 24 guard off (control)
inline std::atomic<int> cmd_fwmenu{-1};    // lab "fwmenu 0|1" closes or opens REFramework's own menu
inline std::atomic<uint64_t> passed{0}, dropped{0}, chars_passed{0}, chars_dropped{0}, guarded{0};
}
