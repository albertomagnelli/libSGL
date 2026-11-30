#include <sgl/engine/RenderSort.hpp>

#include <algorithm>
#include <numeric>

namespace sgl::engine {

std::vector<std::size_t> SortSpriteIndices(const std::span<const SpriteSortKey> keys) {
    std::vector<std::size_t> indices(keys.size());
    std::iota(indices.begin(), indices.end(), std::size_t{0});

    std::stable_sort(indices.begin(), indices.end(), [keys](const std::size_t a,
                                                            const std::size_t b) {
        if (keys[a].sortingOrder != keys[b].sortingOrder) {
            return keys[a].sortingOrder < keys[b].sortingOrder;
        }
        return keys[a].y < keys[b].y;
    });
    return indices;
}

std::vector<std::size_t> SortMeshIndices(const std::span<const MeshSortKey> keys) {
    std::vector<std::size_t> indices(keys.size());
    std::iota(indices.begin(), indices.end(), std::size_t{0});

    std::stable_sort(indices.begin(), indices.end(), [keys](const std::size_t a,
                                                            const std::size_t b) {
        if (keys[a].transparent != keys[b].transparent) {
            return !keys[a].transparent; // opak zuerst
        }
        if (keys[a].transparent) {
            return keys[a].viewDepth < keys[b].viewDepth; // hinten -> vorne
        }
        return keys[a].viewDepth > keys[b].viewDepth; // vorne -> hinten
    });
    return indices;
}

}  // namespace sgl::engine
