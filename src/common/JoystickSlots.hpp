#pragma once

// Stabile Joystick-Slots. Ein einmal vergebener jid bleibt bestehen, bis das
// Gerät getrennt wird; beim Verbinden wird der kleinste freie Slot belegt.
// Die eigentliche evdev-Verwaltung liegt in LinuxJoystick.cpp, diese Hilfs-
// funktion ist bewusst pur und damit testbar.

#include <algorithm>
#include <array>
#include <span>
#include <string>
#include <vector>

#include "sgl/Types.hpp"

namespace sgl::detail {

inline constexpr std::size_t kMaxJoysticks = 16;

struct JoystickSlotChange {
    i32 jid = -1;
    bool connected = false;
};

struct JoystickSlotReconciliation {
    std::array<std::string, kMaxJoysticks> paths{};
    std::vector<JoystickSlotChange> changes;
};

/// Vergleicht die aktuell belegten Slots mit den vorhandenen Gerätepfaden.
/// Liefert die neuen Slot-Belegungen sowie die nötigen Verbindungs-/
/// Trennungsereignisse. Getrennte Geräte werden zuerst gemeldet, danach neue.
[[nodiscard]] inline JoystickSlotReconciliation ReconcileJoystickSlots(
    const std::array<std::string, kMaxJoysticks>& current,
    std::span<const std::string> present) {
    JoystickSlotReconciliation result;
    result.paths = current;

    for (i32 jid = 0; jid < static_cast<i32>(kMaxJoysticks); ++jid) {
        if (result.paths[static_cast<std::size_t>(jid)].empty()) {
            continue;
        }
        const bool found =
            std::find(present.begin(), present.end(),
                      result.paths[static_cast<std::size_t>(jid)]) != present.end();
        if (!found) {
            result.changes.push_back({jid, false});
            result.paths[static_cast<std::size_t>(jid)].clear();
        }
    }

    for (const std::string& path : present) {
        if (path.empty()) {
            continue;
        }
        const bool alreadyAssigned =
            std::find(result.paths.begin(), result.paths.end(), path) != result.paths.end();
        if (alreadyAssigned) {
            continue;
        }

        i32 freeSlot = -1;
        for (i32 jid = 0; jid < static_cast<i32>(kMaxJoysticks); ++jid) {
            if (result.paths[static_cast<std::size_t>(jid)].empty()) {
                freeSlot = jid;
                break;
            }
        }
        if (freeSlot < 0) {
            break; // Keine freien Slots mehr.
        }

        result.paths[static_cast<std::size_t>(freeSlot)] = path;
        result.changes.push_back({freeSlot, true});
    }

    return result;
}

} // namespace sgl::detail
