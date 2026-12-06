#include <catch_amalgamated.hpp>

#include <array>
#include <span>
#include <string>

#include "common/JoystickSlots.hpp"

#if defined(__linux__)
#include <linux/input.h>

#include "common/LinuxJoystickCaps.hpp"
#include "common/LinuxJoystickDedup.hpp"
#endif

using namespace sgl::detail;

namespace {

using SlotPaths = std::array<std::string, kMaxJoysticks>;

std::span<const std::string> SpanOf(const std::array<std::string, 2>& paths) {
    return std::span<const std::string>(paths);
}

} // namespace

TEST_CASE("Joystick-Slots bleiben bei Hotplug stabil", "[joystick][slots]") {
    SlotPaths current{};
    current[0] = "/dev/input/event10";
    current[1] = "/dev/input/event11";

    SECTION("unveränderte Geräte bleiben auf ihrem Slot") {
        const std::array<std::string, 2> present = {current[0], current[1]};
        const auto result = ReconcileJoystickSlots(current, SpanOf(present));
        CHECK(result.changes.empty());
        CHECK(result.paths[0] == current[0]);
        CHECK(result.paths[1] == current[1]);
    }

    SECTION("Gerät in Slot 0 wird entfernt, Slot 1 bleibt") {
        const std::array<std::string, 1> present = {current[1]};
        const auto result = ReconcileJoystickSlots(current, std::span<const std::string>(present));
        REQUIRE(result.changes.size() == 1);
        CHECK(result.changes[0].jid == 0);
        CHECK_FALSE(result.changes[0].connected);
        CHECK(result.paths[0].empty());
        CHECK(result.paths[1] == current[1]);
    }

    SECTION("neues Gerät bekommt den nächsten freien Slot") {
        const std::array<std::string, 3> present = {
            current[0], current[1], "/dev/input/event12"};
        const auto result =
            ReconcileJoystickSlots(current, std::span<const std::string>(present));
        REQUIRE(result.changes.size() == 1);
        CHECK(result.changes[0].jid == 2);
        CHECK(result.changes[0].connected);
        CHECK(result.paths[2] == "/dev/input/event12");
    }

    SECTION("nach dem Entfernen wird der kleinste freie Slot wiederverwendet") {
        SlotPaths empty{};
        const std::array<std::string, 1> present = {"/dev/input/event20"};
        const auto result = ReconcileJoystickSlots(empty, std::span<const std::string>(present));
        REQUIRE(result.changes.size() == 1);
        CHECK(result.changes[0].jid == 0);
        CHECK(result.changes[0].connected);
        CHECK(result.paths[0] == "/dev/input/event20");
    }
}

TEST_CASE("Alle Slots belegt: weitere Geräte werden ignoriert", "[joystick][slots]") {
    SlotPaths current{};
    for (std::size_t i = 0; i < kMaxJoysticks; ++i) {
        current[i] = "/dev/input/event" + std::to_string(i);
    }

    std::array<std::string, kMaxJoysticks + 1> present{};
    for (std::size_t i = 0; i < present.size(); ++i) {
        present[i] = "/dev/input/event" + std::to_string(i);
    }

    const auto result =
        ReconcileJoystickSlots(current, std::span<const std::string>(present));
    CHECK(result.changes.empty());
}

#if defined(__linux__)

namespace {

constexpr std::size_t kKeyBitmapWords = 64;

void SetKeyBit(std::array<unsigned long, kKeyBitmapWords>& bits, int code) {
    const auto index = static_cast<std::size_t>(code);
    bits[index / (sizeof(unsigned long) * 8)] |= 1UL << (index % (sizeof(unsigned long) * 8));
}

} // namespace

TEST_CASE("Nur echte Joystick-Tasten gelten als Joystick", "[joystick][detect]") {
    std::array<unsigned long, kKeyBitmapWords> bits{};

    CHECK_FALSE(HasJoystickButtons(bits.data()));

    SetKeyBit(bits, KEY_A);
    CHECK_FALSE(HasJoystickButtons(bits.data()));

    bits.fill(0);
    SetKeyBit(bits, BTN_LEFT);
    CHECK_FALSE(HasJoystickButtons(bits.data()));

    bits.fill(0);
    SetKeyBit(bits, BTN_SOUTH);
    CHECK(HasJoystickButtons(bits.data()));

    bits.fill(0);
    SetKeyBit(bits, BTN_TRIGGER);
    CHECK(HasJoystickButtons(bits.data()));

    bits.fill(0);
    SetKeyBit(bits, BTN_DPAD_UP);
    CHECK(HasJoystickButtons(bits.data()));

    bits.fill(0);
    SetKeyBit(bits, BTN_TRIGGER_HAPPY1);
    CHECK(HasJoystickButtons(bits.data()));
}

TEST_CASE("Mehrere Event-Nodes desselben Geräts werden erkannt",
          "[joystick][dedup]") {
    CHECK(NormalizeJoystickPhys("usb-0000:c7:00.0-2/input0") ==
          "usb-0000:c7:00.0-2");
    CHECK(MakeJoystickIdentityKey(0x046d, 0xc21d, "usb-0000:c7:00.0-2/input0",
                                  "/dev/input/event14") ==
          MakeJoystickIdentityKey(0x046d, 0xc21d, "usb-0000:c7:00.0-2/input1",
                                  "/dev/input/event15"));

    CHECK(MakeJoystickIdentityKey(0x046d, 0xc21d, "usb-0000:c7:00.0-1/input0",
                                  "/dev/input/event14") !=
          MakeJoystickIdentityKey(0x046d, 0xc21d, "usb-0000:c7:00.0-2/input0",
                                  "/dev/input/event15"));

    // Ohne phys-Pfad bleibt der Event-Pfad der eindeutige Schlüssel.
    CHECK(MakeJoystickIdentityKey(0x046d, 0xc21d, "", "/dev/input/event14") ==
          "/dev/input/event14");
    CHECK(MakeJoystickIdentityKey(0x046d, 0xc21d, "uinput", "/dev/input/event20") ==
          "/dev/input/event20");
}

#endif
