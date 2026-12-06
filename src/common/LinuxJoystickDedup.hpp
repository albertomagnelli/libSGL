#pragma once

// Hilfsfunktionen zur Erkennung mehrerer Event-Nodes desselben physischen
// Geräts. Ein Gamepad kann z. B. einen Joystick- und einen Tastatur-Node
// exponieren; beide teilen sich den USB-Portpfad in EVIOCGPHYS.

#include <string>
#include <string_view>

#include "sgl/Types.hpp"

namespace sgl::detail {

/// Entfernt den Interface-Teil ("/inputN") aus einem EVIOCGPHYS-Pfad.
[[nodiscard]] inline std::string NormalizeJoystickPhys(std::string_view phys) {
    std::string result(phys);
    const std::size_t input = result.rfind("/input");
    if (input != std::string::npos) {
        result.erase(input);
    }
    return result;
}

/// Eindeutiger Schlüssel für ein physisches Gerät. Ohne phys-Pfad wird der
/// Event-Pfad verwendet, damit nichts fälschlich zusammengeführt wird.
[[nodiscard]] inline std::string MakeJoystickIdentityKey(u16 vendor, u16 product,
                                                         std::string_view phys,
                                                         std::string_view path) {
    // Ohne verwertbaren Interface-Pfad ist keine sichere Zuordnung möglich;
    // dann bleibt der Event-Pfad eindeutig. Das schützt u. a. vor falschem
    // Zusammenführen mehrerer uinput-Geräte.
    if (phys.empty() || phys.find("/input") == std::string_view::npos) {
        return std::string(path);
    }
    return std::to_string(vendor) + ':' + std::to_string(product) + ':' +
           NormalizeJoystickPhys(phys);
}

} // namespace sgl::detail
