#include <sgl/engine/Atlas.hpp>

#include <algorithm>

#include <sgl/Render2d.hpp>
#include <sgl/Texture.hpp>

#include "common/Json.hpp"

namespace sgl::engine {
namespace {

f32 JsonFloat(const detail::Json* node, const f32 fallback = 0.0f) {
    return node != nullptr ? node->floatValue(fallback) : fallback;
}

std::string JsonString(const detail::Json* node) {
    return node != nullptr && node->isString() ? node->string() : std::string{};
}

AtlasFrame ParseFrame(const detail::Json& node) {
    AtlasFrame frame;
    const detail::Json* region = node.find("frame");
    if (region == nullptr) region = &node;

    const detail::Json* x = region->find("x");
    const detail::Json* y = region->find("y");
    const detail::Json* w = region->find("w");
    const detail::Json* h = region->find("h");
    frame.region = Rectangle{JsonFloat(x), JsonFloat(y), JsonFloat(w), JsonFloat(h)};

    frame.trimmed = node.find("trimmed") != nullptr && node.find("trimmed")->boolValue();

    if (const detail::Json* sourceSize = node.find("sourceSize")) {
        frame.sourceSize = vec2(JsonFloat(sourceSize->find("w")), JsonFloat(sourceSize->find("h")));
    } else if (const detail::Json* sourceSizeAlt = node.find("spriteSourceSize")) {
        frame.sourceSize = vec2(JsonFloat(sourceSizeAlt->find("w")),
                                JsonFloat(sourceSizeAlt->find("h")));
    }
    if (frame.sourceSize == vec2(0.0f)) frame.sourceSize = vec2(frame.region.width, frame.region.height);

    if (const detail::Json* pivot = node.find("pivot")) {
        frame.pivot = vec2(JsonFloat(pivot->find("x"), 0.5f),
                           JsonFloat(pivot->find("y"), 0.5f));
    }

    return frame;
}

}  // namespace

std::expected<Atlas, std::string> Atlas::LoadFromFile(const std::filesystem::path& path) {
    const detail::Json document = detail::Json::ParseFile(path.string());
    if (!document.isValid()) {
        return std::unexpected("Atlas konnte nicht gelesen werden (" + path.string() +
                               "): " + document.error());
    }

    // LoadFromMemory erwartet Text; hier direkt aus dem Dokument aufbauen.
    Atlas atlas;
    const detail::Json* frames = document.find("frames");
    if (frames == nullptr) {
        return std::unexpected("Atlas: 'frames' fehlt");
    }

    if (frames->isObject()) {
        for (i32 i = 0; i < frames->size(); ++i) {
            atlas.m_frames[frames->keyAt(i)] = ParseFrame(frames->at(i));
        }
    } else if (frames->isArray()) {
        for (i32 i = 0; i < frames->size(); ++i) {
            const detail::Json& entry = frames->at(i);
            const std::string name = JsonString(entry.find("filename"));
            if (name.empty()) continue;
            atlas.m_frames[name] = ParseFrame(entry);
        }
    } else {
        return std::unexpected("Atlas: 'frames' muss Objekt oder Array sein");
    }

    return atlas;
}

std::expected<Atlas, std::string> Atlas::LoadFromMemory(const std::string_view text) {
    const detail::Json document = detail::Json::Parse(text);
    if (!document.isValid()) {
        return std::unexpected("Atlas-JSON ungueltig: " + document.error());
    }

    Atlas atlas;
    const detail::Json* frames = document.find("frames");
    if (frames == nullptr) {
        return std::unexpected("Atlas: 'frames' fehlt");
    }

    if (frames->isObject()) {
        for (i32 i = 0; i < frames->size(); ++i) {
            atlas.m_frames[frames->keyAt(i)] = ParseFrame(frames->at(i));
        }
    } else if (frames->isArray()) {
        for (i32 i = 0; i < frames->size(); ++i) {
            const detail::Json& entry = frames->at(i);
            const std::string name = JsonString(entry.find("filename"));
            if (name.empty()) continue;
            atlas.m_frames[name] = ParseFrame(entry);
        }
    } else {
        return std::unexpected("Atlas: 'frames' muss Objekt oder Array sein");
    }

    return atlas;
}

bool Atlas::contains(const std::string_view name) const {
    return m_frames.contains(std::string(name));
}

const AtlasFrame* Atlas::tryGetFrame(const std::string_view name) const {
    const auto found = m_frames.find(std::string(name));
    return found == m_frames.end() ? nullptr : &found->second;
}

Rectangle Atlas::getRegion(const std::string_view name) const {
    const AtlasFrame* frame = tryGetFrame(name);
    return frame != nullptr ? frame->region : Rectangle{};
}

std::vector<std::string> Atlas::frameNames() const {
    std::vector<std::string> names;
    names.reserve(m_frames.size());
    for (const auto& [name, frame] : m_frames) {
        (void)frame;
        names.push_back(name);
    }
    std::sort(names.begin(), names.end());
    return names;
}

std::array<NinePatchSlice, 9> ComputeNinePatch(const AtlasFrame& frame,
                                               const Rectangle destination,
                                               NinePatchMargins margins) {
    const f32 width = std::max(frame.region.width, 0.0f);
    const f32 height = std::max(frame.region.height, 0.0f);

    const f32 left = std::clamp(margins.left, 0.0f, width);
    const f32 right = std::clamp(margins.right, 0.0f, width - left);
    const f32 top = std::clamp(margins.top, 0.0f, height);
    const f32 bottom = std::clamp(margins.bottom, 0.0f, height - top);

    const f32 destLeft = std::clamp(left, 0.0f, destination.width);
    const f32 destRight = std::clamp(right, 0.0f, destination.width - destLeft);
    const f32 destTop = std::clamp(top, 0.0f, destination.height);
    const f32 destBottom = std::clamp(bottom, 0.0f, destination.height - destTop);

    const std::array<f32, 3> sourceX = {frame.region.x, frame.region.x + left,
                                        frame.region.x + width - right};
    const std::array<f32, 3> sourceY = {frame.region.y, frame.region.y + top,
                                        frame.region.y + height - bottom};
    const std::array<f32, 3> sourceW = {left, width - left - right, right};
    const std::array<f32, 3> sourceH = {top, height - top - bottom, bottom};

    const std::array<f32, 3> destX = {destination.x, destination.x + destLeft,
                                      destination.x + destination.width - destRight};
    const std::array<f32, 3> destY = {destination.y, destination.y + destTop,
                                      destination.y + destination.height - destBottom};
    const std::array<f32, 3> destW = {destLeft, destination.width - destLeft - destRight,
                                      destRight};
    const std::array<f32, 3> destH = {destTop, destination.height - destTop - destBottom,
                                      destBottom};

    std::array<NinePatchSlice, 9> slices{};
    std::size_t index = 0;
    for (std::size_t row = 0; row < 3; ++row) {
        for (std::size_t column = 0; column < 3; ++column) {
            slices[index++] = NinePatchSlice{
                Rectangle{sourceX[column], sourceY[row], sourceW[column], sourceH[row]},
                Rectangle{destX[column], destY[row], destW[column], destH[row]}};
        }
    }
    return slices;
}

void DrawNinePatch(const Texture2d& texture, const AtlasFrame& frame, const Rectangle destination,
                   const NinePatchMargins margins, const Color tint) {
    for (const NinePatchSlice& slice : ComputeNinePatch(frame, destination, margins)) {
        if (slice.source.width <= 0.0f || slice.source.height <= 0.0f ||
            slice.destination.width <= 0.0f || slice.destination.height <= 0.0f) {
            continue;
        }
        DrawTexture(texture, slice.source, slice.destination, vec2(0.0f), 0.0f, tint);
    }
}

}  // namespace sgl::engine
