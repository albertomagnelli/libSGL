#include <catch_amalgamated.hpp>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>

#include <sgl/Image.hpp>
#include <sgl/Resources.hpp>

using namespace sgl;

namespace {

std::filesystem::path PrepareDirectory() {
    const std::filesystem::path directory =
        std::filesystem::temp_directory_path() / "sgl_resource_tests";
    std::filesystem::remove_all(directory);
    std::filesystem::create_directories(directory);
    return directory;
}

std::filesystem::path WriteImage(const std::filesystem::path& path, const u8 red) {
    Image image(2, 2, ImageFormat::Rgba);
    image.fill(std::array<u8, 4>{red, 40, 60, 255});
    ImageIO::Save(image, path);
    return path;
}

} // namespace

TEST_CASE("ResourceCache cached gleiche Pfade und liefert stabile Handles", "[resources]") {
    const std::filesystem::path directory = PrepareDirectory();
    const std::filesystem::path imagePath = WriteImage(directory / "pixel.png", 200);

    ResourceManager manager;
    const auto first = manager.loadImage(imagePath);
    const auto second = manager.loadImage(imagePath);
    REQUIRE(first.has_value());
    REQUIRE(second.has_value());
    REQUIRE((*first).isValid());
    REQUIRE((*second).isValid());
    REQUIRE((*first).get() == (*second).get());
    REQUIRE(manager.images().size() == 1);

    const auto missing = manager.loadImage(directory / "missing.png");
    REQUIRE_FALSE(missing.has_value());
    REQUIRE(missing.error().code == ResourceErrorCode::FileNotFound);

    std::filesystem::remove_all(directory);
}

TEST_CASE("ResourceCache adopt, find, remove und clear", "[resources]") {
    const std::filesystem::path directory = PrepareDirectory();
    const std::filesystem::path imagePath = WriteImage(directory / "adopt.png", 10);

    ResourceCache<Image> cache;
    const ResourceId id = ResourceId::FromString("adopted");
    const ResourceHandle<Image> handle = cache.adopt(id, imagePath, Image(1, 1, ImageFormat::Rgba));

    REQUIRE(handle.isValid());
    REQUIRE(cache.contains(id));
    REQUIRE(cache.find(id).get() == handle.get());
    REQUIRE(cache.pathOf(id) == imagePath);
    REQUIRE(cache.remove(id));
    REQUIRE_FALSE(cache.contains(id));
    REQUIRE(cache.size() == 0);

    std::filesystem::remove_all(directory);
}

TEST_CASE("ResourceManager laedt und reloadet Bilder ueber Datei-Timestamps", "[resources]") {
    const std::filesystem::path directory = PrepareDirectory();
    const std::filesystem::path imagePath = WriteImage(directory / "reload.png", 20);

    ResourceManager manager;
    const auto loaded = manager.loadImage(imagePath);
    REQUIRE(loaded.has_value());
    const ResourceId id = (*loaded).id;
    REQUIRE(manager.images().hasChanged(id) == false);

    WriteImage(imagePath, 220);
    const auto newer = std::filesystem::last_write_time(imagePath) + std::chrono::seconds(1);
    std::filesystem::last_write_time(imagePath, newer);

    REQUIRE(manager.images().hasChanged(id));
    REQUIRE(manager.reloadChanged() >= 1);
    REQUIRE_FALSE(manager.images().hasChanged(id));

    std::filesystem::remove_all(directory);
}

TEST_CASE("ResourceManager parst Manifeste und erkennt doppelte IDs", "[resources]") {
    const std::filesystem::path directory = PrepareDirectory();
    const std::filesystem::path manifestPath = directory / "assets.json";

    {
        std::ofstream file(manifestPath);
        file << R"({
            "root": "assets",
            "images": { "hero": "hero.png" },
            "models": { "level": "level.glb" },
            "fonts3d": { "ui": "ui.ttf" },
            "sounds": { "coin": "coin.wav" }
        })";
    }

    ResourceManager manager;
    const auto manifest = manager.loadManifest(manifestPath);
    if (!manifest) {
        FAIL(manifest.error().message);
    }
    REQUIRE(manifest.has_value());
    REQUIRE(manifest->entries.size() == 4);
    REQUIRE(manifest->root == (directory / "assets").lexically_normal());

    const ResourceEntry* hero = manifest->find(ResourceId::FromString("hero"));
    REQUIRE(hero != nullptr);
    REQUIRE(hero->kind == ResourceKind::Image);
    REQUIRE(hero->path == (directory / "assets" / "hero.png").lexically_normal());

    {
        std::ofstream file(manifestPath);
        file << R"({
            "images": { "same": "a.png" },
            "sounds": { "same": "b.wav" }
        })";
    }

    const auto duplicate = manager.loadManifest(manifestPath);
    REQUIRE_FALSE(duplicate.has_value());
    REQUIRE(duplicate.error().code == ResourceErrorCode::DuplicateId);

    std::filesystem::remove_all(directory);
}

TEST_CASE("AsyncResource laedt CPU-Ressourcen im Hintergrund", "[resources]") {
    const std::filesystem::path directory = PrepareDirectory();
    const std::filesystem::path imagePath = WriteImage(directory / "async.png", 140);

    ResourceManager manager;
    const ResourceId id = ResourceId::FromString("async-image");
    AsyncResource<Image> async = manager.loadImageAsync(id, imagePath);
    REQUIRE(async.isLoading());

    async.wait();
    REQUIRE(async.isReady());
    REQUIRE(async.getResult().has_value());

    auto result = async.takeResult();
    REQUIRE(result.has_value());
    const ResourceHandle<Image> handle =
        manager.images().adopt(async.getId(), async.getPath(), std::move(*result));
    REQUIRE(handle.isValid());
    REQUIRE(manager.images().contains(id));

    std::filesystem::remove_all(directory);
}

TEST_CASE("ResourceManager loest relative Pfade gegen den Root auf", "[resources]") {
    const std::filesystem::path directory = PrepareDirectory();
    WriteImage(directory / "rooted.png", 50);

    ResourceManager manager(directory);
    const auto handle = manager.loadImage("rooted.png");
    REQUIRE(handle.has_value());
    REQUIRE((*handle).isValid());
    REQUIRE(manager.resolve("rooted.png") == (directory / "rooted.png").lexically_normal());

    std::filesystem::remove_all(directory);
}

TEST_CASE("ResourceManager::load<T> dispatcht auf die typisierten Caches", "[resources][generic]") {
    const std::filesystem::path directory = PrepareDirectory();
    const std::filesystem::path imagePath = WriteImage(directory / "generic.png", 80);

    ResourceManager manager;
    const auto image = manager.load<Image>(imagePath);
    REQUIRE(image.has_value());
    REQUIRE((*image).isValid());
    REQUIRE(manager.images().size() == 1);

    const auto missing = manager.load<Image>(directory / "missing.png");
    REQUIRE_FALSE(missing.has_value());

    std::filesystem::remove_all(directory);
}
