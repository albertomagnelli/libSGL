// Joystick/Gamepad-Test: alle Achsen, Buttons und Hats visualisieren.
//
// Tasten:
//   J / → / ←   Joystick wechseln
//   1–9, 0      Joystick 0–9 direkt wählen
//   P           vollständigen Zustand auf der Konsole ausgeben
//   ESC         beenden
//
// Der obere Bereich zeigt die Rohdaten des Joysticks (alle Achsen, Buttons,
// Hats). Y-Achsen (Index 1 und 4) werden senkrecht dargestellt, alle anderen
// waagerecht. Es gilt die GLFW/SDL-Konvention: negativ = oben, positiv = unten.
// Unten rechts wird – falls vorhanden – die Gamepad-Zuordnung mit allen 6
// Achsen und 15 Buttons dargestellt; LY und RY sind senkrecht.

#include "ExampleCommon.hpp"

#include <algorithm>
#include <cstdio>
#include <iomanip>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

constexpr int kButtonCell = 26;
constexpr int kButtonGap = 6;
constexpr int kGamepadCell = 30;
constexpr int kWindowWidth = 1440;
constexpr int kWindowHeight = 820;
constexpr int kPanelX = 1120;
constexpr int kPanelWidth = 300;
constexpr int kPanelRowHeight = 42;

bool HatHas(sgl::JoystickHat value, sgl::JoystickHat flag) {
    return (static_cast<int>(value) & static_cast<int>(flag)) != 0;
}

std::string HatName(sgl::JoystickHat hat) {
    switch (hat) {
    case sgl::JoystickHat::Centered: return "Centered";
    case sgl::JoystickHat::Up: return "Up";
    case sgl::JoystickHat::Right: return "Right";
    case sgl::JoystickHat::Down: return "Down";
    case sgl::JoystickHat::Left: return "Left";
    case sgl::JoystickHat::RightUp: return "RightUp";
    case sgl::JoystickHat::RightDown: return "RightDown";
    case sgl::JoystickHat::LeftDown: return "LeftDown";
    case sgl::JoystickHat::LeftUp: return "LeftUp";
    }
    return "?";
}

const char* GamepadButtonName(sgl::GamepadButton button) {
    switch (button) {
    case sgl::GamepadButton::A: return "A";
    case sgl::GamepadButton::B: return "B";
    case sgl::GamepadButton::X: return "X";
    case sgl::GamepadButton::Y: return "Y";
    case sgl::GamepadButton::LeftBumper: return "LB";
    case sgl::GamepadButton::RightBumper: return "RB";
    case sgl::GamepadButton::Back: return "Back";
    case sgl::GamepadButton::Start: return "Start";
    case sgl::GamepadButton::Guide: return "Guide";
    case sgl::GamepadButton::LeftThumb: return "LS";
    case sgl::GamepadButton::RightThumb: return "RS";
    case sgl::GamepadButton::DPadUp: return "DPadUp";
    case sgl::GamepadButton::DPadRight: return "DPadRight";
    case sgl::GamepadButton::DPadDown: return "DPadDown";
    case sgl::GamepadButton::DPadLeft: return "DPadLeft";
    case sgl::GamepadButton::Count: break;
    }
    return "?";
}

const char* AxisName(sgl::GamepadAxis axis) {
    switch (axis) {
    case sgl::GamepadAxis::LeftX: return "LX";
    case sgl::GamepadAxis::LeftY: return "LY";
    case sgl::GamepadAxis::RightX: return "RX";
    case sgl::GamepadAxis::RightY: return "RY";
    case sgl::GamepadAxis::LeftTrigger: return "LT";
    case sgl::GamepadAxis::RightTrigger: return "RT";
    case sgl::GamepadAxis::Count: break;
    }
    return "?";
}

void DrawAxisBar(ivec2 origin, ivec2 size, ivec2 framebuffer, f32 value, float red, float green,
                 float blue) {
    example::DrawRectTopLeft(origin, size, framebuffer, 0.13f, 0.15f, 0.20f);

    const int centerX = origin.x + size.x / 2;
    example::DrawRectTopLeft(ivec2(centerX - 1, origin.y), ivec2(2, size.y), framebuffer, 0.40f,
                             0.44f, 0.52f);

    const f32 clamped = std::clamp(value, -1.0f, 1.0f);
    const int travel = std::max(size.x / 2 - 7, 1);
    const int markerX = centerX + static_cast<int>(clamped * static_cast<f32>(travel));
    example::DrawRectTopLeft(ivec2(markerX - 4, origin.y - 2), ivec2(8, size.y + 4), framebuffer,
                             red, green, blue);
}

void DrawAxisBarVertical(ivec2 origin, ivec2 size, ivec2 framebuffer, f32 value, float red,
                         float green, float blue) {
    example::DrawRectTopLeft(origin, size, framebuffer, 0.13f, 0.15f, 0.20f);

    const int centerY = origin.y + size.y / 2;
    example::DrawRectTopLeft(ivec2(origin.x, centerY - 1), ivec2(size.x, 2), framebuffer, 0.40f,
                             0.44f, 0.52f);

    const f32 clamped = std::clamp(value, -1.0f, 1.0f);
    const int travel = std::max(size.y / 2 - 7, 1);
    // GLFW/SDL-Konvention: negativ = oben, positiv = unten.
    const int markerY = centerY + static_cast<int>(clamped * static_cast<f32>(travel));
    example::DrawRectTopLeft(ivec2(origin.x - 2, markerY - 4), ivec2(size.x + 4, 8), framebuffer,
                             red, green, blue);
}

void DrawButton(ivec2 origin, int cell, ivec2 framebuffer, bool pressed, float red, float green,
                float blue) {
    example::DrawRectTopLeft(origin, ivec2(cell, cell), framebuffer, 0.34f, 0.38f, 0.46f);
    example::DrawRectTopLeft(ivec2(origin.x + 2, origin.y + 2), ivec2(cell - 4, cell - 4),
                             framebuffer, pressed ? red : 0.10f, pressed ? green : 0.12f,
                             pressed ? blue : 0.16f);
}

void DrawHat(ivec2 origin, int cell, ivec2 framebuffer, sgl::JoystickHat hat) {
    example::DrawRectTopLeft(ivec2(origin.x, origin.y), ivec2(cell * 3, cell * 3), framebuffer,
                             0.10f, 0.12f, 0.16f);
    example::DrawRectTopLeft(ivec2(origin.x + cell, origin.y + cell), ivec2(cell, cell),
                             framebuffer, 0.30f, 0.34f, 0.42f);

    const bool up = HatHas(hat, sgl::JoystickHat::Up);
    const bool right = HatHas(hat, sgl::JoystickHat::Right);
    const bool down = HatHas(hat, sgl::JoystickHat::Down);
    const bool left = HatHas(hat, sgl::JoystickHat::Left);

    if (up) {
        example::DrawRectTopLeft(ivec2(origin.x + cell, origin.y), ivec2(cell, cell), framebuffer,
                                 1.0f, 0.55f, 0.1f);
    }
    if (right) {
        example::DrawRectTopLeft(ivec2(origin.x + cell * 2, origin.y + cell), ivec2(cell, cell),
                                 framebuffer, 1.0f, 0.55f, 0.1f);
    }
    if (down) {
        example::DrawRectTopLeft(ivec2(origin.x + cell, origin.y + cell * 2), ivec2(cell, cell),
                                 framebuffer, 1.0f, 0.55f, 0.1f);
    }
    if (left) {
        example::DrawRectTopLeft(ivec2(origin.x, origin.y + cell), ivec2(cell, cell), framebuffer,
                                 1.0f, 0.55f, 0.1f);
    }
}

struct DeviceSummary {
    i32 jid = -1;
    std::string name;
    std::string guid;
    std::string gamepadName;
    bool gamepad = false;
};

std::vector<DeviceSummary> CollectDevices() {
    std::vector<DeviceSummary> devices;
    for (i32 jid = 0; jid <= sgl::JoystickLast; ++jid) {
        if (!sgl::IsJoystickPresent(jid)) {
            continue;
        }

        DeviceSummary device;
        device.jid = jid;
        device.name = sgl::GetJoystickName(jid);
        device.guid = sgl::GetJoystickGuid(jid);
        device.gamepad = sgl::IsGamepad(jid);
        if (device.gamepad) {
            device.gamepadName = sgl::GetGamepadName(jid);
        }
        devices.push_back(std::move(device));
    }
    return devices;
}

std::string TruncateText(std::string_view text, std::size_t maxBytes) {
    if (text.size() <= maxBytes) {
        return std::string(text);
    }

    std::size_t cut = maxBytes;
    while (cut > 0 && (static_cast<unsigned char>(text[cut]) & 0xC0) == 0x80) {
        --cut;
    }
    return std::string(text.substr(0, cut)) + "...";
}

i32 FirstPreferred(const std::vector<DeviceSummary>& devices) {
    for (const DeviceSummary& device : devices) {
        if (device.gamepad) {
            return device.jid;
        }
    }
    return devices.empty() ? -1 : devices.front().jid;
}

i32 NextPresent(i32 start, int direction) {
    constexpr i32 count = sgl::JoystickLast + 1;
    for (i32 step = 1; step <= count; ++step) {
        const i32 jid = (start + direction * step + count) % count;
        if (sgl::IsJoystickPresent(jid)) {
            return jid;
        }
    }
    return -1;
}

void PrintOverview(const std::vector<DeviceSummary>& devices) {
    std::ostringstream out;
    out << "Geräte (" << devices.size() << "):\n";
    if (devices.empty()) {
        out << "  (keine)\n";
    }
    for (const DeviceSummary& device : devices) {
        out << "  [" << device.jid << "] " << device.name << "  GUID=" << device.guid;
        if (device.gamepad) {
            out << "  Gamepad: " << device.gamepadName;
        } else {
            out << "  kein Mapping";
        }
        out << '\n';
    }
    SLOGI << out.str();
}

void DrawDevicePanel(sgl::Batch2d& batch, const std::vector<DeviceSummary>& devices,
                     i32 selected) {
    using namespace sgl;

    const float panelX = static_cast<float>(kPanelX);
    const float panelWidth = static_cast<float>(kPanelWidth);

    BeginBatch2d(&batch);
    DrawRectangle(Rectangle{panelX, 16.0f, panelWidth, 788.0f}, Color(18, 21, 28, 240));
    DrawRectangle(Rectangle{panelX, 16.0f, panelWidth, 2.0f}, Color(70, 82, 105, 255));
    DrawText("Geräte (" + std::to_string(devices.size()) + ")",
             vec2(panelX + 16.0f, 28.0f), 20.0f, WHITE);

    float y = 64.0f;
    if (devices.empty()) {
        DrawText("Keine Geräte", vec2(panelX + 16.0f, y), 16.0f, GRAY);
    }

    for (const DeviceSummary& device : devices) {
        if (device.jid == selected) {
            DrawRectangle(Rectangle{panelX + 8.0f, y - 4.0f, panelWidth - 16.0f,
                                    static_cast<float>(kPanelRowHeight - 4)},
                          Color(30, 55, 95, 255));
        }

        DrawRectangle(Rectangle{panelX + 16.0f, y + 7.0f, 8.0f, 8.0f},
                      device.gamepad ? Color(60, 220, 120, 255) : Color(240, 160, 50, 255));

        DrawText("[" + std::to_string(device.jid) + "] " + TruncateText(device.name, 22),
                 vec2(panelX + 32.0f, y), 16.0f,
                 device.jid == selected ? WHITE : LIGHTGRAY);

        const std::string subtitle =
            (device.gamepad ? std::string("Gamepad: ") + TruncateText(device.gamepadName, 20)
                            : std::string("kein Mapping"));
        DrawText(subtitle, vec2(panelX + 32.0f, y + 19.0f), 12.0f,
                 device.gamepad ? Color(140, 225, 175, 255) : GRAY);

        y += static_cast<float>(kPanelRowHeight);
    }

    DrawText("J / Pfeiltasten wechseln, P Zustand", vec2(panelX + 16.0f, 772.0f), 12.0f,
             GRAY);
    EndBatch2d();
}

void PrintState(i32 jid) {
    if (jid < 0 || !sgl::IsJoystickPresent(jid)) {
        SLOGI("Kein Joystick ausgewählt.");
        return;
    }

    const auto axes = sgl::GetJoystickAxes(jid);
    const auto buttons = sgl::GetJoystickButtons(jid);
    const auto hats = sgl::GetJoystickHats(jid);

    std::ostringstream out;
    out << "Joystick " << jid << " '" << sgl::GetJoystickName(jid) << "'  GUID="
        << sgl::GetJoystickGuid(jid) << '\n';

    out << "  Achsen (" << axes.size() << "):\n";
    out << std::showpos << std::fixed << std::setprecision(3);
    for (std::size_t i = 0; i < axes.size(); ++i) {
        out << "    [" << std::setw(2) << i << "] " << axes[i];
        if ((i + 1) % 4 == 0) {
            out << '\n';
        } else {
            out << "  ";
        }
    }
    if (axes.size() % 4 != 0) {
        out << '\n';
    }
    out << std::noshowpos;
    out << "  (Y-Achsen: negativ = oben, positiv = unten)\n";

    out << "  Buttons (" << buttons.size() << "):\n";
    for (std::size_t i = 0; i < buttons.size(); ++i) {
        out << "    [" << std::setw(2) << i << "]=" << (buttons[i] != 0 ? 1 : 0);
        if ((i + 1) % 8 == 0) {
            out << '\n';
        } else {
            out << "  ";
        }
    }
    if (buttons.size() % 8 != 0) {
        out << '\n';
    }

    out << "  Hats (" << hats.size() << "):";
    for (std::size_t i = 0; i < hats.size(); ++i) {
        out << " [" << i << "]=" << HatName(hats[i]);
    }
    out << '\n';

    if (const auto gamepad = sgl::GetGamepadState(jid)) {
        out << "  Gamepad '" << sgl::GetGamepadName(jid) << "':\n";
        out << std::showpos << std::fixed << std::setprecision(3);
        for (int i = 0; i < static_cast<int>(sgl::GamepadAxis::Count); ++i) {
            out << "    " << std::setw(2) << AxisName(static_cast<sgl::GamepadAxis>(i)) << " = "
                << gamepad->axes[static_cast<std::size_t>(i)];
            if ((i + 1) % 3 == 0) {
                out << '\n';
            } else {
                out << "  ";
            }
        }
        out << std::noshowpos << "    Buttons:";
        for (int i = 0; i < static_cast<int>(sgl::GamepadButton::Count); ++i) {
            if (gamepad->buttons[static_cast<std::size_t>(i)] != 0) {
                out << ' ' << GamepadButtonName(static_cast<sgl::GamepadButton>(i));
            }
        }
        out << '\n';
    } else {
        out << "  Kein Gamepad-Mapping.\n";
    }

    SLOGI << out.str();
}

} // namespace

int main() {
    auto window = example::CreateWindow("sgl – Joystick-Test", kWindowWidth, kWindowHeight);
    if (!window) {
        return 1;
    }

    sgl::PollEvents();

    std::vector<DeviceSummary> devices = CollectDevices();
    i32 selected = FirstPreferred(devices);
    if (selected < 0) {
        selected = 0;
    }

    sgl::Batch2d panelBatch;

    auto updateTitle = [&]() {
        const std::vector<DeviceSummary> currentDevices = CollectDevices();
        if (sgl::IsJoystickPresent(selected)) {
            const auto axes = sgl::GetJoystickAxes(selected);
            const auto buttons = sgl::GetJoystickButtons(selected);
            const auto hats = sgl::GetJoystickHats(selected);
            window->setTitle(
                "sgl – Joystick " + std::to_string(selected) + ": " +
                sgl::GetJoystickName(selected) + " (" + std::to_string(axes.size()) +
                " Achsen, " + std::to_string(buttons.size()) + " Buttons, " +
                std::to_string(hats.size()) + " Hats)" +
                (sgl::IsGamepad(selected) ? " [Gamepad]" : " [kein Mapping]") + " – " +
                std::to_string(currentDevices.size()) + " Geräte");
        } else {
            window->setTitle("sgl – Joystick-Test (" +
                             std::to_string(currentDevices.size()) +
                             " Geräte, keine Auswahl)");
        }
    };

    auto select = [&](i32 jid) {
        if (jid < 0) {
            jid = FirstPreferred(CollectDevices());
        }
        if (jid < 0) {
            SLOGI("Kein Joystick ausgewählt.");
            return;
        }
        if (!sgl::IsJoystickPresent(jid)) {
            SLOGI("Joystick %d ist nicht vorhanden.", static_cast<int>(jid));
            return;
        }
        selected = jid;
        updateTitle();
        SLOGI("Ausgewählt: Joystick %d '%s'\n", static_cast<int>(selected),
              sgl::GetJoystickName(selected).c_str());
        PrintState(selected);
    };

    updateTitle();
    example::PrintKeyHelp(
        "J/←/→ Joystick wechseln, 1–9/0 direkt wählen, P Zustand, L Geräte, ESC beenden.");
    PrintOverview(devices);
    PrintState(selected);

    sgl::SetJoystickCallback([&](i32 jid, bool connected) {
        SLOGI("Hotplug: Joystick %d %s\n", static_cast<int>(jid),
              connected ? "verbunden" : "getrennt");
        const std::vector<DeviceSummary> currentDevices = CollectDevices();
        PrintOverview(currentDevices);
        if (!sgl::IsJoystickPresent(selected)) {
            select(FirstPreferred(currentDevices));
        } else {
            updateTitle();
        }
    });

    window->setKeyCallback([&](sgl::Key key, i32, sgl::KeyAction action, sgl::Modifiers) {
        if (action != sgl::KeyAction::Press) {
            return;
        }
        switch (key) {
        case sgl::Key::Escape:
            window->setCloseRequested(true);
            break;
        case sgl::Key::J:
            select(NextPresent(selected, 1));
            break;
        case sgl::Key::Right:
            select(NextPresent(selected, 1));
            break;
        case sgl::Key::Left:
            select(NextPresent(selected, -1));
            break;
        case sgl::Key::P:
            PrintState(selected);
            break;
        case sgl::Key::L:
            PrintOverview(CollectDevices());
            break;
        default:
            if (key >= sgl::Key::Num1 && key <= sgl::Key::Num9) {
                select(static_cast<i32>(key) - static_cast<i32>(sgl::Key::Num1));
            } else if (key == sgl::Key::Num0) {
                select(9);
            }
            break;
        }
    });

    while (!window->isCloseRequested()) {
        sgl::PollEvents();

        const ivec2 framebuffer = window->getFramebufferSize();
        example::ClearBackground(0.05f, 0.06f, 0.09f);
        const std::vector<DeviceSummary> currentDevices = CollectDevices();

        if (!sgl::IsJoystickPresent(selected)) {
            example::DrawRectTopLeft(ivec2(framebuffer.x / 2 - 260, framebuffer.y / 2 - 40),
                                     ivec2(520, 80), framebuffer, 0.16f, 0.08f, 0.08f);
            DrawDevicePanel(panelBatch, currentDevices, selected);
            sgl::BeginRender2d(&panelBatch);
            sgl::EndRender2d();
            window->swapBuffers();
            continue;
        }

        const auto axes = sgl::GetJoystickAxes(selected);
        const auto buttons = sgl::GetJoystickButtons(selected);
        const auto hats = sgl::GetJoystickHats(selected);
        const auto gamepad = sgl::GetGamepadState(selected);

        // ------------------------------------------------------------------
        // Rohdaten: alle Achsen. Y-Achsen (Index 1 und 4) werden senkrecht
        // dargestellt, alle anderen waagerecht. Bis zu 12 Achsen.
        // ------------------------------------------------------------------
        constexpr int axisCellWidth = 160;
        constexpr int axisCellHeight = 100;
        const int displayAxes = std::min<int>(static_cast<int>(axes.size()), 12);
        const int rawRows = std::max(1, (displayAxes + 2) / 3);
        for (int i = 0; i < displayAxes; ++i) {
            const int column = i % 3;
            const int row = i / 3;
            const ivec2 cell(24 + column * axisCellWidth, 64 + row * axisCellHeight);
            const f32 value = axes[static_cast<std::size_t>(i)];
            const float red = value >= 0.0f ? 1.0f : 0.25f;
            const float green = value >= 0.0f ? 0.55f : 0.65f;
            const float blue = value >= 0.0f ? 0.10f : 1.0f;

            if (i == 1 || i == 4) {
                // Y-Achse: senkrechter Balken, positiv = unten.
                DrawAxisBarVertical(ivec2(cell.x + 72, cell.y + 10), ivec2(16, 80), framebuffer,
                                    value, red, green, blue);
            } else {
                DrawAxisBar(ivec2(cell.x + 15, cell.y + 42), ivec2(130, 16), framebuffer, value,
                            red, green, blue);
            }
        }

        // ------------------------------------------------------------------
        // Rohdaten: alle Buttons (bis zu 48)
        // ------------------------------------------------------------------
        constexpr int rawButtonColumns = 16;
        for (std::size_t i = 0; i < buttons.size() && i < 48; ++i) {
            const int column = static_cast<int>(i) % rawButtonColumns;
            const int row = static_cast<int>(i) / rawButtonColumns;
            const ivec2 origin(520 + column * (kButtonCell + kButtonGap),
                               64 + row * (kButtonCell + kButtonGap));
            DrawButton(origin, kButtonCell, framebuffer, buttons[i] != 0, 0.2f, 0.9f, 0.4f);
        }

        // ------------------------------------------------------------------
        // Rohdaten: Hats
        // ------------------------------------------------------------------
        const int rawButtonRows =
            std::max(1, (static_cast<int>(std::min<std::size_t>(buttons.size(), 48)) + 15) / 16);
        const int hatsY = std::max(180, 64 + rawButtonRows * (kButtonCell + kButtonGap) + 8);
        for (std::size_t i = 0; i < hats.size() && i < 4; ++i) {
            DrawHat(ivec2(520 + static_cast<int>(i) * 92, hatsY), 20, framebuffer, hats[i]);
        }

        // ------------------------------------------------------------------
        // Gamepad-Zuordnung
        // ------------------------------------------------------------------
        const int gamepadY =
            std::max(64 + rawRows * axisCellHeight, hatsY + 3 * 20 + 12) + 24;
        if (gamepad) {
            // LX/RX waagerecht, LY/RY senkrecht, Trigger waagerecht.
            auto gamepadAxis = [&](sgl::GamepadAxis axis) {
                return gamepad->axes[static_cast<std::size_t>(axis)];
            };
            DrawAxisBar(ivec2(24, gamepadY + 50), ivec2(150, 16), framebuffer,
                        gamepadAxis(sgl::GamepadAxis::LeftX), 0.2f, 0.65f, 1.0f);
            DrawAxisBarVertical(ivec2(200, gamepadY), ivec2(16, 100), framebuffer,
                                gamepadAxis(sgl::GamepadAxis::LeftY), 0.2f, 0.65f, 1.0f);
            DrawAxisBar(ivec2(240, gamepadY + 50), ivec2(150, 16), framebuffer,
                        gamepadAxis(sgl::GamepadAxis::RightX), 0.2f, 0.65f, 1.0f);
            DrawAxisBarVertical(ivec2(416, gamepadY), ivec2(16, 100), framebuffer,
                                gamepadAxis(sgl::GamepadAxis::RightY), 0.2f, 0.65f, 1.0f);
            DrawAxisBar(ivec2(24, gamepadY + 120), ivec2(150, 16), framebuffer,
                        gamepadAxis(sgl::GamepadAxis::LeftTrigger), 0.2f, 0.65f, 1.0f);
            DrawAxisBar(ivec2(240, gamepadY + 120), ivec2(150, 16), framebuffer,
                        gamepadAxis(sgl::GamepadAxis::RightTrigger), 0.2f, 0.65f, 1.0f);

            const ivec2 base(600, gamepadY);
            auto pressed = [&](sgl::GamepadButton button) {
                return gamepad->buttons[static_cast<std::size_t>(button)] != 0;
            };
            auto draw = [&](sgl::GamepadButton button, ivec2 position, float red, float green,
                            float blue) {
                DrawButton(position, kGamepadCell, framebuffer, pressed(button), red, green, blue);
            };

            // Schultertasten
            draw(sgl::GamepadButton::LeftBumper, ivec2(base.x, base.y), 0.9f, 0.8f, 0.2f);
            draw(sgl::GamepadButton::RightBumper, ivec2(base.x + 260, base.y), 0.9f, 0.8f, 0.2f);

            // Back / Guide / Start
            draw(sgl::GamepadButton::Back, ivec2(base.x, base.y + 50), 0.7f, 0.7f, 0.9f);
            draw(sgl::GamepadButton::Guide, ivec2(base.x + 110, base.y + 50), 0.8f, 0.8f, 0.8f);
            draw(sgl::GamepadButton::Start, ivec2(base.x + 220, base.y + 50), 0.7f, 0.7f, 0.9f);

            // D-Pad
            draw(sgl::GamepadButton::DPadUp, ivec2(base.x + 45, base.y + 100), 0.9f, 0.4f, 0.2f);
            draw(sgl::GamepadButton::DPadLeft, ivec2(base.x, base.y + 145), 0.9f, 0.4f, 0.2f);
            draw(sgl::GamepadButton::DPadRight, ivec2(base.x + 90, base.y + 145), 0.9f, 0.4f, 0.2f);
            draw(sgl::GamepadButton::DPadDown, ivec2(base.x + 45, base.y + 190), 0.9f, 0.4f, 0.2f);

            // Face-Buttons
            draw(sgl::GamepadButton::Y, ivec2(base.x + 270, base.y + 95), 0.9f, 0.9f, 0.2f);
            draw(sgl::GamepadButton::X, ivec2(base.x + 235, base.y + 130), 0.2f, 0.5f, 1.0f);
            draw(sgl::GamepadButton::B, ivec2(base.x + 305, base.y + 130), 1.0f, 0.3f, 0.3f);
            draw(sgl::GamepadButton::A, ivec2(base.x + 270, base.y + 165), 0.2f, 1.0f, 0.4f);

            // Stick-Klicks
            draw(sgl::GamepadButton::LeftThumb, ivec2(base.x + 45, base.y + 230), 0.4f, 0.9f, 0.9f);
            draw(sgl::GamepadButton::RightThumb, ivec2(base.x + 220, base.y + 230), 0.4f, 0.9f,
                 0.9f);
        }

        DrawDevicePanel(panelBatch, currentDevices, selected);
        sgl::BeginRender2d(&panelBatch);
        sgl::EndRender2d();

        window->swapBuffers();
    }

    window.reset();
    sgl::Terminate();
    return 0;
}
