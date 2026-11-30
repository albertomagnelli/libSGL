#include <sgl/engine/TilemapCollider.hpp>

#include <cstddef>

namespace sgl::engine {
namespace {

constexpr u32 kTileIdMask = 0x0FFFFFFFu;

bool IsTruthy(const std::string& value) {
    return value == "true" || value == "1" || value == "yes";
}

const Tileset* FindTileset(const Tilemap& map, const u32 gid) {
    const u32 id = gid & kTileIdMask;
    const auto& tilesets = map.getTilesets();
    for (auto it = tilesets.rbegin(); it != tilesets.rend(); ++it) {
        if (id >= it->firstGid) return &*it;
    }
    return nullptr;
}

}  // namespace

std::vector<Aabb2d> BuildColliders(const Tilemap& map, const std::string_view layerName) {
    std::vector<Aabb2d> colliders;

    for (const TileLayer& layer : map.getLayers()) {
        if (!layerName.empty() && layer.name != layerName) continue;

        for (i32 y = 0; y < layer.height; ++y) {
            for (i32 x = 0; x < layer.width; ++x) {
                const std::size_t index =
                    static_cast<std::size_t>(y) * static_cast<std::size_t>(layer.width) +
                    static_cast<std::size_t>(x);
                if (index >= layer.gids.size()) break;

                const u32 gid = layer.gids[index];
                if ((gid & kTileIdMask) == 0) continue;

                const Tileset* tileset = FindTileset(map, gid);
                if (tileset == nullptr) continue;

                const u32 localId = (gid & kTileIdMask) - tileset->firstGid;
                const auto properties = tileset->tileProperties.find(localId);
                if (properties == tileset->tileProperties.end()) continue;

                const auto collider = properties->second.find("collider");
                if (collider == properties->second.end() || !IsTruthy(collider->second)) {
                    continue;
                }

                const vec2 position(
                    static_cast<f32>(x) * static_cast<f32>(map.getTileWidth()) + layer.offsetX,
                    static_cast<f32>(y) * static_cast<f32>(map.getTileHeight()) + layer.offsetY);
                const vec2 size(static_cast<f32>(map.getTileWidth()),
                                static_cast<f32>(map.getTileHeight()));
                colliders.push_back(Aabb2d{position, position + size});
            }
        }
    }

    for (const TileObject& object : map.getObjects()) {
        if (!layerName.empty() && object.layer != layerName) continue;
        if (!object.visible || object.size.x <= 0.0f || object.size.y <= 0.0f) continue;
        colliders.push_back(Aabb2d{object.position, object.position + object.size});
    }

    return colliders;
}

}  // namespace sgl::engine
