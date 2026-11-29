#pragma once

// Gemeinsame Helfer fuer die Beispiele: MSAA-Zyklus und Frame-Ausgabe.
// Nur Beispielcode, nicht Teil der libSGL-API.

#include <sgl/sgl.hpp>

#include <filesystem>

namespace sgl::examples {

inline SampleCount NextSampleCount(const SampleCount current) {
    switch (current) {
        case SampleCount::One: return SampleCount::Two;
        case SampleCount::Two: return SampleCount::Four;
        case SampleCount::Four: return SampleCount::Eight;
        default: return SampleCount::One;
    }
}

inline SampleCount SampleCountFromInt(const i32 value) {
    switch (value) {
        case 8: return SampleCount::Eight;
        case 4: return SampleCount::Four;
        case 2: return SampleCount::Two;
        default: return SampleCount::One;
    }
}

inline void SaveFrame(Framebuffer& target, const std::filesystem::path& path) {
    Image image = target.readPixels();
    image.flipVertically();
    ImageIO::Save(image, path);
}

}  // namespace sgl::examples
