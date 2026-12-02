// ─────────────────────────────────────────────────────────────────────────────
// sgl_fontgen – erzeugt binäre SGL-Schriften aus TrueType/OpenType-Dateien.
//
//   sgl_fontgen font.ttf -o font.sglfont --mode bitmap --size 20
//   sgl_fontgen font.ttf -o font.sglfont --mode sdf --size 32 --spread 4
//   sgl_fontgen font.ttf -o font.sglfont --mode msdf --size 32
//   sgl_fontgen font.ttf -o font.sglfont --mode mesh --depth 0.1
//
// Das Ergebnis enthält Metriken, Glyphentabelle, Kerning und entweder ein
// eingebettetes PNG (Bitmap/SDF/MSDF) oder gebackene Glyphennetze (Mesh).
// Geladen wird es mit Font::Load bzw. Font3d::FromFile – die Endung ist frei.
// ─────────────────────────────────────────────────────────────────────────────

#include <sgl/Font.hpp>
#include <sgl/Image.hpp>
#include <sgl/MeshFont.hpp>

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {

struct Options {
    std::filesystem::path input;
    std::filesystem::path output;
    std::filesystem::path preview;
    std::string mode{"sdf"};
    std::string family;
    std::string charset{"default"};
    std::string codepoints;
    f32 size{-1.0f};
    f32 spread{0.0f};
    f32 depth{0.1f};
    sgl::MeshQuality quality{sgl::MeshQuality::Normal};
    bool help{false};
};

void PrintUsage() {
    std::printf(
        "sgl_fontgen – binäre Schrift aus TTF/OTF erzeugen\n"
        "\n"
        "Aufruf:\n"
        "  sgl_fontgen <font.ttf> [Optionen]\n"
        "\n"
        "Optionen:\n"
        "  -o, --output <datei>     Zieldatei (Default: <font>.sglfont)\n"
        "  -m, --mode <modus>       bitmap | sdf | msdf | mesh (Default: sdf)\n"
        "  -s, --size <px>          EM-Größe im Atlas (Default: 20/32)\n"
        "  -r, --spread <px>        SDF/MSDF-Spread, 0 = automatisch\n"
        "  -d, --depth <em>         Mesh-Extrusionstiefe (Default: 0.1)\n"
        "  -q, --quality <stufe>    low | normal | high (nur mesh)\n"
        "  -c, --charset <satz>     default | ascii | latin1 | all | <datei>\n"
        "      --codepoints <spec>  0x20-0x7E,0xA0-0xFF,U+20AC\n"
        "      --family <name>      Family-Name in der Datei\n"
        "      --preview <png>      Atlas-Vorschau (nicht bei mesh)\n"
        "  -h, --help               diese Hilfe\n");
}

bool ParseFloat(const std::string& text, f32& value) {
    if (text.empty()) return false;
    char* end = nullptr;
    errno = 0;
    const f32 parsed = std::strtof(text.c_str(), &end);
    if (errno != 0 || end == text.c_str() || *end != '\0' ||
        !std::isfinite(parsed)) {
        return false;
    }
    value = parsed;
    return true;
}

bool ParseCodepointNumber(const std::string& text, const int inheritedBase,
                          u32& value, int& usedBase) {
    if (text.empty()) return false;

    int base = inheritedBase;
    std::size_t offset = 0;
    if (text.size() > 2 && (text[0] == 'U' || text[0] == 'u') &&
        text[1] == '+') {
        base = 16;
        offset = 2;
    } else if (text.size() > 2 && text[0] == '0' &&
               (text[1] == 'x' || text[1] == 'X')) {
        base = 16;
        offset = 2;
    } else if (base == 0) {
        base = 10;
    }

    const std::string digits = text.substr(offset);
    if (digits.empty()) return false;
    char* end = nullptr;
    errno = 0;
    const unsigned long parsed =
        std::strtoul(digits.c_str(), &end, base);
    if (errno != 0 || end == digits.c_str() || *end != '\0' ||
        parsed > 0x10FFFFul ||
        (parsed >= 0xD800ul && parsed <= 0xDFFFul)) {
        return false;
    }
    value = static_cast<u32>(parsed);
    usedBase = base;
    return true;
}

std::optional<std::vector<u32>> ParseCodepointSpec(const std::string& spec) {
    std::vector<u32> codepoints;
    std::size_t position = 0;
    while (position < spec.size()) {
        while (position < spec.size() &&
               (std::isspace(static_cast<unsigned char>(spec[position])) != 0 ||
                spec[position] == ',')) {
            ++position;
        }
        if (position >= spec.size()) break;

        const std::size_t begin = position;
        while (position < spec.size() &&
               std::isspace(static_cast<unsigned char>(spec[position])) == 0 &&
               spec[position] != ',') {
            ++position;
        }
        const std::string token = spec.substr(begin, position - begin);
        if (token.empty()) continue;

        const std::size_t dash = token.find('-', 1);
        if (dash == std::string::npos) {
            u32 value = 0;
            int base = 0;
            if (!ParseCodepointNumber(token, 0, value, base)) {
                return std::nullopt;
            }
            codepoints.push_back(value);
            continue;
        }

        const std::string leftText = token.substr(0, dash);
        const std::string rightText = token.substr(dash + 1);
        u32 left = 0;
        u32 right = 0;
        int leftBase = 0;
        int rightBase = 0;
        if (!ParseCodepointNumber(leftText, 0, left, leftBase) ||
            !ParseCodepointNumber(rightText, leftBase, right, rightBase) ||
            right < left) {
            return std::nullopt;
        }
        for (u32 value = left; value <= right; ++value) {
            codepoints.push_back(value);
            if (value == 0x10FFFFu) break;
        }
    }

    std::sort(codepoints.begin(), codepoints.end());
    codepoints.erase(std::unique(codepoints.begin(), codepoints.end()),
                     codepoints.end());
    return codepoints;
}

std::optional<std::string> ReadTextFile(const std::filesystem::path& file) {
    std::ifstream input(file, std::ios::binary);
    if (!input) return std::nullopt;
    std::string text((std::istreambuf_iterator<char>(input)),
                     std::istreambuf_iterator<char>());
    return text;
}

std::vector<u32> BuildCharset(const Options& options) {
    if (!options.codepoints.empty()) {
        const auto parsed = ParseCodepointSpec(options.codepoints);
        if (!parsed.has_value()) {
            throw std::runtime_error("Ungültige --codepoints-Angabe: " +
                                     options.codepoints);
        }
        return *parsed;
    }

    if (options.charset == "default") {
        return {};
    }
    if (options.charset == "ascii") {
        std::vector<u32> codepoints;
        for (u32 codepoint = 32; codepoint <= 126; ++codepoint) {
            codepoints.push_back(codepoint);
        }
        return codepoints;
    }
    if (options.charset == "latin1") {
        std::vector<u32> codepoints;
        for (u32 codepoint = 32; codepoint <= 126; ++codepoint) {
            codepoints.push_back(codepoint);
        }
        for (u32 codepoint = 160; codepoint <= 255; ++codepoint) {
            codepoints.push_back(codepoint);
        }
        return codepoints;
    }
    if (options.charset == "all") {
        std::vector<u32> codepoints = sgl::EnumerateCodepoints(options.input);
        if (codepoints.empty()) {
            throw std::runtime_error(
                "Die Schrift enthält keine Unicode-Codepoints.");
        }
        return codepoints;
    }

    const std::filesystem::path charsetFile = options.charset;
    const auto text = ReadTextFile(charsetFile);
    if (!text.has_value()) {
        throw std::runtime_error(
            "Unbekannter Charset oder nicht lesbare Datei: " +
            options.charset);
    }
    const auto parsed = ParseCodepointSpec(*text);
    if (!parsed.has_value()) {
        throw std::runtime_error("Ungültige Codepoint-Liste in " +
                                 charsetFile.string());
    }
    return *parsed;
}

bool ParseQuality(const std::string& text, sgl::MeshQuality& quality) {
    if (text == "low") {
        quality = sgl::MeshQuality::Low;
        return true;
    }
    if (text == "normal") {
        quality = sgl::MeshQuality::Normal;
        return true;
    }
    if (text == "high") {
        quality = sgl::MeshQuality::High;
        return true;
    }
    return false;
}

bool ParseArguments(const int argc, char** argv, Options& options,
                    std::string& error) {
    for (int index = 1; index < argc; ++index) {
        const std::string argument = argv[index];
        auto nextValue = [&](std::string& value) {
            if (index + 1 >= argc) return false;
            value = argv[++index];
            return true;
        };

        if (argument == "-h" || argument == "--help") {
            options.help = true;
        } else if (argument == "-o" || argument == "--output") {
            std::string value;
            if (!nextValue(value)) {
                error = "Wert für " + argument + " fehlt";
                return false;
            }
            options.output = value;
        } else if (argument == "-m" || argument == "--mode") {
            if (!nextValue(options.mode)) {
                error = "Wert für " + argument + " fehlt";
                return false;
            }
        } else if (argument == "-s" || argument == "--size") {
            std::string value;
            if (!nextValue(value) || !ParseFloat(value, options.size)) {
                error = "Ungültige Größe für " + argument;
                return false;
            }
        } else if (argument == "-r" || argument == "--spread") {
            std::string value;
            if (!nextValue(value) || !ParseFloat(value, options.spread)) {
                error = "Ungültiger Spread für " + argument;
                return false;
            }
        } else if (argument == "-d" || argument == "--depth") {
            std::string value;
            if (!nextValue(value) || !ParseFloat(value, options.depth)) {
                error = "Ungültige Tiefe für " + argument;
                return false;
            }
        } else if (argument == "-q" || argument == "--quality") {
            std::string value;
            if (!nextValue(value) || !ParseQuality(value, options.quality)) {
                error = "Ungültige Qualität: " + value;
                return false;
            }
        } else if (argument == "-c" || argument == "--charset") {
            if (!nextValue(options.charset)) {
                error = "Wert für " + argument + " fehlt";
                return false;
            }
        } else if (argument == "--codepoints") {
            if (!nextValue(options.codepoints)) {
                error = "Wert für " + argument + " fehlt";
                return false;
            }
        } else if (argument == "--family") {
            if (!nextValue(options.family)) {
                error = "Wert für " + argument + " fehlt";
                return false;
            }
        } else if (argument == "--preview") {
            std::string value;
            if (!nextValue(value)) {
                error = "Wert für " + argument + " fehlt";
                return false;
            }
            options.preview = value;
        } else if (!argument.empty() && argument[0] == '-') {
            error = "Unbekannte Option: " + argument;
            return false;
        } else if (options.input.empty()) {
            options.input = argument;
        } else {
            error = "Unerwartetes Argument: " + argument;
            return false;
        }
    }
    return true;
}

int Run(const Options& options) {
    if (options.input.empty()) {
        throw std::runtime_error("Eingabeschrift fehlt.");
    }
    if (!std::filesystem::exists(options.input)) {
        throw std::runtime_error("Eingabeschrift nicht gefunden: " +
                                 options.input.string());
    }

    std::filesystem::path output = options.output;
    if (output.empty()) {
        output = options.input;
        output.replace_extension(".sglfont");
    }

    const std::string& mode = options.mode;
    if (mode != "bitmap" && mode != "sdf" && mode != "msdf" &&
        mode != "mesh") {
        throw std::runtime_error("Unbekannter Modus: " + mode);
    }

    const std::vector<u32> charset = BuildCharset(options);
    const std::span<const u32> codepoints =
        charset.empty() ? std::span<const u32>{}
                        : std::span<const u32>(charset);

    if (mode == "mesh") {
        if (!options.preview.empty()) {
            std::fprintf(stderr,
                         "Hinweis: --preview wird für Mesh-Schriften "
                         "ignoriert.\n");
        }
        const sgl::Font3d font = sgl::Font3d::FromFile(options.input);
        font.saveBinary(output, options.depth, options.quality, codepoints);

        std::vector<u32> baked = charset;
        if (baked.empty()) {
            for (u32 codepoint = 32; codepoint <= 126; ++codepoint) {
                baked.push_back(codepoint);
            }
            for (u32 codepoint = 160; codepoint <= 255; ++codepoint) {
                baked.push_back(codepoint);
            }
        }
        std::sort(baked.begin(), baked.end());
        baked.erase(std::unique(baked.begin(), baked.end()), baked.end());
        baked.erase(std::remove_if(baked.begin(), baked.end(),
                                   [&font](const u32 codepoint) {
                                       return !font.hasGlyph(codepoint);
                                   }),
                    baked.end());
        std::printf("Mesh-Schrift: %zu Glyphen -> %s\n", baked.size(),
                    output.string().c_str());
        return 0;
    }

    f32 size = options.size;
    if (size <= 0.0f) {
        size = mode == "bitmap" ? 20.0f : 32.0f;
    }

    sgl::Font font;
    if (mode == "bitmap") {
        font = sgl::Font::LoadBitmap(options.input, size, codepoints);
    } else if (mode == "sdf") {
        font = sgl::Font::LoadSdf(options.input, size, options.spread,
                                  codepoints);
    } else {
        font = sgl::Font::LoadMsdf(options.input, size, options.spread,
                                   codepoints);
    }

    font.saveBinary(output, options.family);
    if (!options.preview.empty()) {
        sgl::ImageIO::Save(font.getAtlas(), options.preview);
    }
    std::printf("%s-Schrift: %llu Glyphen, Atlas %dx%d -> %s\n",
                mode.c_str(),
                static_cast<unsigned long long>(font.getGlyphs().size()),
                font.getAtlas().getWidth(), font.getAtlas().getHeight(),
                output.string().c_str());
    return 0;
}

}  // namespace

int main(const int argc, char** argv) {
    Options options;
    std::string error;
    if (!ParseArguments(argc, argv, options, error)) {
        std::fprintf(stderr, "Fehler: %s\n\n", error.c_str());
        PrintUsage();
        return 1;
    }
    if (options.help) {
        PrintUsage();
        return 0;
    }

    try {
        return Run(options);
    } catch (const std::exception& exception) {
        std::fprintf(stderr, "Fehler: %s\n", exception.what());
        return 1;
    }
}
