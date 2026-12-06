#pragma once

// Erkennung von echten Joystick-/Gamepad-Event-Nodes anhand der
// Linux-Input-Capabilities. Reine Achsgeräte (z. B. Tablets oder Pedale ohne
// Joystick-Tasten) werden bewusst nicht als Joystick akzeptiert.

#include <cstddef>

#include <linux/input.h>

namespace sgl::detail {
namespace joystick_caps_detail {

inline bool TestBit(const unsigned long* bits, int code) {
    const auto index = static_cast<std::size_t>(code);
    return (bits[index / (sizeof(unsigned long) * 8)] &
            (1UL << (index % (sizeof(unsigned long) * 8)))) != 0;
}

inline bool RangeHasBit(const unsigned long* bits, int first, int last) {
    for (int code = first; code <= last; ++code) {
        if (TestBit(bits, code)) {
            return true;
        }
    }
    return false;
}

} // namespace joystick_caps_detail

/// True, wenn der Event-Node mindestens eine echte Joystick-/Gamepad-Taste
/// besitzt. Tastaturen (KEY_*), Mäuse (BTN_LEFT/...) und reine Achsgeräte
/// liefern false.
inline bool HasJoystickButtons(const unsigned long* keyBits) {
    using namespace joystick_caps_detail;
    return RangeHasBit(keyBits, BTN_JOYSTICK, BTN_THUMBR) ||
           RangeHasBit(keyBits, BTN_DPAD_UP, BTN_DPAD_LEFT) ||
           RangeHasBit(keyBits, BTN_TRIGGER_HAPPY1, BTN_TRIGGER_HAPPY40);
}

} // namespace sgl::detail
