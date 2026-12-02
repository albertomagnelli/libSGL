#include <catch_amalgamated.hpp>

#include <algorithm>
#include <array>
#include <filesystem>
#include <span>
#include <vector>

#include <sgl/Image.hpp>

using namespace sgl;

TEST_CASE("Image erzeugen, füllen und lesen", "[image]") {
    Image image(4, 3, ImageFormat::Rgba, 0);
    REQUIRE(image.getWidth() == 4);
    REQUIRE(image.getHeight() == 3);
    REQUIRE(image.getChannelCount() == 4);
    REQUIRE_FALSE(image.isEmpty());

    image.fill(std::array<u8, 4>{1, 2, 3, 4});
    REQUIRE(image.getPixel(0, 0) == std::array<u8, 4>{1, 2, 3, 4});
    REQUIRE(image.getPixel(3, 2) == std::array<u8, 4>{1, 2, 3, 4});

    image.setChannel(1, 1, 0, 200);
    REQUIRE(image.getChannel(1, 1, 0) == 200);

    image.fill(static_cast<u8>(7));
    REQUIRE(image.getChannel(0, 0, 0) == 7);
}

TEST_CASE("Image spiegeln, drehen und skalieren", "[image]") {
    Image image(2, 2, ImageFormat::Gray);
    image.setChannel(0, 0, 0, 1);
    image.setChannel(1, 0, 0, 2);
    image.setChannel(0, 1, 0, 3);
    image.setChannel(1, 1, 0, 4);

    const Image flipped = image.flippedHorizontally();
    REQUIRE(flipped.getChannel(0, 0, 0) == 2);
    REQUIRE(flipped.getChannel(1, 0, 0) == 1);

    const Image rotated = image.rotated(90);
    REQUIRE(rotated.getWidth() == 2);
    REQUIRE(rotated.getHeight() == 2);
    REQUIRE(rotated.getChannel(0, 0, 0) == 3);

    const Image scaled = image.scaled(1, 1, Interpolation::Nearest);
    REQUIRE(scaled.getWidth() == 1);
    REQUIRE(scaled.getHeight() == 1);

    const Image rgb = image.converted(ImageFormat::Rgb);
    REQUIRE(rgb.getChannelCount() == 3);
}

TEST_CASE("Image als PNG kodieren und wieder laden", "[image]") {
    Image image(3, 2, ImageFormat::Rgba);
    image.fill(std::array<u8, 4>{10, 20, 30, 255});

    const std::vector<u8> encoded = ImageIO::Encode(image, ImageFileFormat::Png);
    REQUIRE_FALSE(encoded.empty());

    const Image loaded = ImageIO::LoadFromMemory(encoded);
    REQUIRE(loaded.getWidth() == 3);
    REQUIRE(loaded.getHeight() == 2);
    REQUIRE(loaded.getChannelCount() == 4);
    REQUIRE(loaded.getPixel(0, 0) == std::array<u8, 4>{10, 20, 30, 255});
}

TEST_CASE("ImageIO speichert und lädt Dateien", "[image][io]") {
    Image image(3, 2, ImageFormat::Rgba);
    image.fill(std::array<u8, 4>{10, 20, 30, 255});

    const std::filesystem::path file =
        std::filesystem::temp_directory_path() / "sgl-imageio-test.png";
    std::filesystem::remove(file);

    ImageIO::Save(image, file);
    REQUIRE(std::filesystem::exists(file));

    const Image loaded = ImageIO::Load(file);
    REQUIRE(loaded.getWidth() == 3);
    REQUIRE(loaded.getHeight() == 2);
    REQUIRE(loaded.getPixel(0, 0) == std::array<u8, 4>{10, 20, 30, 255});

    std::filesystem::remove(file);
}

TEST_CASE("ImageIO Try-Varianten melden Fehler ohne Ausnahmen", "[image][io]") {
    const std::filesystem::path missing =
        std::filesystem::temp_directory_path() / "sgl-imageio-does-not-exist.png";
    std::filesystem::remove(missing);

    const auto loadResult = ImageIO::TryLoad(missing);
    REQUIRE_FALSE(loadResult.has_value());
    REQUIRE(*loadResult.error().what() != '\0');

    const auto memoryResult = ImageIO::TryLoadFromMemory({});
    REQUIRE_FALSE(memoryResult.has_value());
    REQUIRE(*memoryResult.error().what() != '\0');

    Image empty;
    const auto encodeResult = ImageIO::TryEncode(empty, ImageFileFormat::Png);
    REQUIRE_FALSE(encodeResult.has_value());

    const std::filesystem::path unsupported =
        std::filesystem::temp_directory_path() / "sgl-imageio-test.unknown";
    const auto saveResult = ImageIO::TrySave(empty, unsupported);
    REQUIRE_FALSE(saveResult.has_value());
}

TEST_CASE("ImageIO Try-Varianten runden PNG im Speicher", "[image][io]") {
    Image image(2, 2, ImageFormat::Rgba);
    image.fill(std::array<u8, 4>{1, 2, 3, 255});

    const auto encoded = ImageIO::TrySaveToMemory(image, ImageFileFormat::Png);
    REQUIRE(encoded.has_value());
    REQUIRE_FALSE(encoded->empty());

    const auto decoded = ImageIO::TryLoadFromMemory(*encoded);
    REQUIRE(decoded.has_value());
    REQUIRE(decoded->getWidth() == 2);
    REQUIRE(decoded->getHeight() == 2);
    REQUIRE(decoded->getPixel(0, 0) == std::array<u8, 4>{1, 2, 3, 255});

    const std::filesystem::path file =
        std::filesystem::temp_directory_path() / "sgl-imageio-try-test.png";
    std::filesystem::remove(file);

    const auto saved = ImageIO::TrySave(image, file);
    REQUIRE(saved.has_value());
    REQUIRE(std::filesystem::exists(file));

    const auto loaded = ImageIO::TryLoad(file);
    REQUIRE(loaded.has_value());
    REQUIRE(loaded->getWidth() == 2);

    std::filesystem::remove(file);
}

// ─── Bildgenerierung ────────────────────────────────────────────────────────

TEST_CASE("GenImageGradientHorizontal interpoliert variable Farbstopps",
          "[image][gen]") {
    Image image(5, 1, ImageFormat::Rgba);
    const std::array<Color, 3> colors{Color{255, 0, 0, 255},
                                      Color{0, 255, 0, 255},
                                      Color{0, 0, 255, 255}};

    const Image& returned = GenImageGradientHorizontal(image, colors);
    REQUIRE(&returned == &image);
    REQUIRE(image.getPixel(0, 0) == std::array<u8, 4>{255, 0, 0, 255});
    REQUIRE(image.getPixel(2, 0) == std::array<u8, 4>{0, 255, 0, 255});
    REQUIRE(image.getPixel(4, 0) == std::array<u8, 4>{0, 0, 255, 255});
}

TEST_CASE("GenImageGradientVertical und Radial fuellen die Endpunkte",
          "[image][gen]") {
    const std::array<Color, 2> colors{Color{0, 0, 0, 255},
                                      Color{255, 255, 255, 255}};

    Image vertical(1, 3, ImageFormat::Rgba);
    GenImageGradientVertical(vertical, colors);
    REQUIRE(vertical.getPixel(0, 0) == std::array<u8, 4>{0, 0, 0, 255});
    REQUIRE(vertical.getPixel(0, 2) == std::array<u8, 4>{255, 255, 255, 255});

    Image radial(3, 3, ImageFormat::Rgba);
    GenImageGradientRadial(radial, colors);
    REQUIRE(radial.getPixel(1, 1) == std::array<u8, 4>{0, 0, 0, 255});
    REQUIRE(radial.getPixel(0, 0) == std::array<u8, 4>{255, 255, 255, 255});
}

TEST_CASE("GenImageWhiteNoise ist deterministisch und respektiert factor",
          "[image][gen]") {
    Image first(8, 8, ImageFormat::Gray);
    Image second(8, 8, ImageFormat::Gray);
    GenImageWhiteNoise(first, 1.0f, 42);
    GenImageWhiteNoise(second, 1.0f, 42);
    REQUIRE(std::equal(first.getData(), first.getData() + first.getByteSize(),
                       second.getData()));

    Image other(8, 8, ImageFormat::Gray);
    GenImageWhiteNoise(other, 1.0f, 43);
    REQUIRE_FALSE(std::equal(first.getData(),
                             first.getData() + first.getByteSize(),
                             other.getData()));

    Image zero(4, 4, ImageFormat::Gray);
    GenImageWhiteNoise(zero, 0.0f, 7);
    for (i32 y = 0; y < zero.getHeight(); ++y) {
        for (i32 x = 0; x < zero.getWidth(); ++x) {
            REQUIRE(zero.getChannel(x, y, 0) == 0);
        }
    }
}

TEST_CASE("GenImagePerlinNoise ist deterministisch und variiert", "[image][gen]") {
    Image first(32, 32, ImageFormat::Gray);
    Image second(32, 32, ImageFormat::Gray);
    GenImagePerlinNoise(first, 4.0f, 3, 2.0f, 0.5f, 1234);
    GenImagePerlinNoise(second, 4.0f, 3, 2.0f, 0.5f, 1234);
    REQUIRE(std::equal(first.getData(), first.getData() + first.getByteSize(),
                       second.getData()));

    const u8 reference = first.getChannel(0, 0, 0);
    bool varied = false;
    for (i32 y = 0; y < first.getHeight() && !varied; ++y) {
        for (i32 x = 0; x < first.getWidth(); ++x) {
            if (first.getChannel(x, y, 0) != reference) {
                varied = true;
                break;
            }
        }
    }
    REQUIRE(varied);
}

TEST_CASE("GenImageCellular ist deterministisch und validiert cellSize",
          "[image][gen]") {
    Image first(32, 32, ImageFormat::Gray);
    Image second(32, 32, ImageFormat::Gray);
    GenImageCellular(first, 8, 0.9f, 5);
    GenImageCellular(second, 8, 0.9f, 5);
    REQUIRE(std::equal(first.getData(), first.getData() + first.getByteSize(),
                       second.getData()));

    REQUIRE_THROWS_AS(GenImageCellular(first, 0), ImageError);
}

TEST_CASE("GenImage-Funktionen validieren leere Bilder und Farben", "[image][gen]") {
    Image empty;
    REQUIRE_THROWS_AS(GenImageWhiteNoise(empty), ImageError);
    REQUIRE_THROWS_AS(GenImagePerlinNoise(empty), ImageError);
    REQUIRE_THROWS_AS(GenImageCellular(empty), ImageError);

    Image image(4, 4, ImageFormat::Gray);
    REQUIRE_THROWS_AS(GenImageGradientHorizontal(image, std::span<const Color>{}),
                      ImageError);
    REQUIRE_THROWS_AS(GenImageGradientVertical(image, std::span<const Color>{}),
                      ImageError);
    REQUIRE_THROWS_AS(GenImageGradientRadial(image, std::span<const Color>{}),
                      ImageError);
}
