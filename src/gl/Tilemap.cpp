#include <sgl/Tilemap.hpp>

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <fstream>
#include <sstream>
#include <unordered_map>
#include <utility>

#include <sgl/Render2d.hpp>

#include "common/Json.hpp"

namespace sgl {
namespace {

std::string ReadTextFile(const std::filesystem::path& file) {
    std::ifstream stream(file, std::ios::binary);
    if (!stream) {
        throw TilemapError("Datei nicht lesbar: " + file.string());
    }
    std::ostringstream buffer;
    buffer << stream.rdbuf();
    return buffer.str();
}

i32 JsonInt(const detail::Json* value, const i32 fallback = 0) {
    return value != nullptr ? value->intValue(fallback) : fallback;
}

f32 JsonFloat(const detail::Json* value, const f32 fallback = 0.0f) {
    return value != nullptr ? value->floatValue(fallback) : fallback;
}

bool JsonBool(const detail::Json* value, const bool fallback = false) {
    return value != nullptr ? value->boolValue(fallback) : fallback;
}

std::string JsonString(const detail::Json* value, const std::string& fallback = {}) {
    return value != nullptr && value->isString() ? value->string() : fallback;
}

std::string JsonValueAsString(const detail::Json* value) {
    if (value == nullptr) return {};
    if (value->isString()) return value->string();
    if (value->kind() == detail::Json::Type::Bool) return value->boolValue() ? "true" : "false";
    if (value->isNumber()) {
        std::ostringstream stream;
        stream << value->number();
        return stream.str();
    }
    return {};
}

struct XmlNode {
    std::string name;
    std::unordered_map<std::string, std::string> attributes;
    std::vector<XmlNode> children;
    std::string text;

    [[nodiscard]] const std::string& attr(const std::string_view key,
                                          const std::string& fallback = {}) const {
        if (const auto found = attributes.find(std::string(key)); found != attributes.end()) {
            return found->second;
        }
        return fallback;
    }

    [[nodiscard]] const XmlNode* child(const std::string_view name) const {
        for (const XmlNode& node : children) {
            if (node.name == name) {
                return &node;
            }
        }
        return nullptr;
    }

    [[nodiscard]] bool hasAttribute(const std::string_view key) const {
        return attributes.contains(std::string(key));
    }
};

std::string DecodeXmlEntities(std::string_view value) {
    std::string result;
    result.reserve(value.size());
    for (std::size_t i = 0; i < value.size(); ++i) {
        if (value[i] != '&') {
            result.push_back(value[i]);
            continue;
        }
        const std::size_t end = value.find(';', i + 1);
        if (end == std::string_view::npos) {
            result.push_back('&');
            continue;
        }
        const std::string_view entity = value.substr(i + 1, end - i - 1);
        if (entity == "amp")
            result.push_back('&');
        else if (entity == "lt")
            result.push_back('<');
        else if (entity == "gt")
            result.push_back('>');
        else if (entity == "quot")
            result.push_back('"');
        else if (entity == "apos")
            result.push_back('\'');
        else {
            result.append(value.substr(i, end - i + 1));
        }
        i = end;
    }
    return result;
}

class XmlParser {
public:
    explicit XmlParser(const std::string_view text) : m_text(text) {}

    XmlNode parse() {
        XmlNode root;
        std::vector<XmlNode*> stack;

        while (m_position < m_text.size()) {
            if (m_text[m_position] != '<') {
                const std::size_t end = m_text.find('<', m_position);
                const std::string_view chunk =
                    m_text.substr(m_position, end == std::string_view::npos ? std::string_view::npos
                                                                            : end - m_position);
                if (!stack.empty()) {
                    stack.back()->text += DecodeXmlEntities(chunk);
                }
                m_position = end == std::string_view::npos ? m_text.size() : end;
                continue;
            }

            if (starts_with("<?")) {
                skip_until("?>");
                continue;
            }
            if (starts_with("<!--")) {
                skip_until("-->");
                continue;
            }
            if (starts_with("<![CDATA[")) {
                const std::size_t end = m_text.find("]]>", m_position + 9);
                if (end == std::string_view::npos) {
                    throw TilemapError("XML: nicht abgeschlossenes CDATA");
                }
                if (!stack.empty()) {
                    stack.back()->text.append(m_text.substr(m_position + 9, end - m_position - 9));
                }
                m_position = end + 3;
                continue;
            }
            if (starts_with("<!")) {
                skip_until(">");
                continue;
            }
            if (starts_with("</")) {
                m_position += 2;
                skip_space();
                const std::string_view name = read_name();
                skip_space();
                if (m_position >= m_text.size() || m_text[m_position] != '>') {
                    throw TilemapError("XML: fehlerhaftes schliessendes Tag");
                }
                ++m_position;
                if (stack.empty() || stack.back()->name != name) {
                    throw TilemapError("XML: unerwartetes schliessendes Tag: " + std::string(name));
                }
                stack.pop_back();
                continue;
            }

            ++m_position;
            skip_space();
            const std::string_view name = read_name();
            if (name.empty()) {
                throw TilemapError("XML: Tag ohne Namen");
            }

            XmlNode node;
            node.name = std::string(name);
            skip_space();
            while (m_position < m_text.size() && m_text[m_position] != '>' && !starts_with("/>")) {
                const std::string_view key = read_name();
                if (key.empty()) {
                    throw TilemapError("XML: ungueltiges Attribut");
                }
                skip_space();
                if (m_position >= m_text.size() || m_text[m_position] != '=') {
                    throw TilemapError("XML: Attribut ohne '='");
                }
                ++m_position;
                skip_space();
                if (m_position >= m_text.size() ||
                    (m_text[m_position] != '"' && m_text[m_position] != '\'')) {
                    throw TilemapError("XML: Attributwert ohne Anfuehrungszeichen");
                }
                const char quote = m_text[m_position++];
                const std::size_t end = m_text.find(quote, m_position);
                if (end == std::string_view::npos) {
                    throw TilemapError("XML: nicht abgeschlossener Attributwert");
                }
                node.attributes.emplace(std::string(key), DecodeXmlEntities(m_text.substr(
                                                              m_position, end - m_position)));
                m_position = end + 1;
                skip_space();
            }

            const bool selfClosing = starts_with("/>");
            if (selfClosing) {
                m_position += 2;
            } else {
                ++m_position;
            }

            XmlNode* inserted = nullptr;
            if (stack.empty()) {
                root = std::move(node);
                inserted = &root;
            } else {
                stack.back()->children.push_back(std::move(node));
                inserted = &stack.back()->children.back();
            }
            if (!selfClosing) {
                stack.push_back(inserted);
            }
        }

        if (stack.size() > 0) {
            throw TilemapError("XML: nicht geschlossene Tags");
        }
        return root;
    }

private:
    [[nodiscard]] bool starts_with(const std::string_view value) const {
        return m_text.substr(m_position, value.size()) == value;
    }

    void skip_until(const std::string_view value) {
        const std::size_t end = m_text.find(value, m_position);
        if (end == std::string_view::npos) {
            throw TilemapError("XML: nicht abgeschlossener Block");
        }
        m_position = end + value.size();
    }

    void skip_space() {
        while (m_position < m_text.size() &&
               std::isspace(static_cast<unsigned char>(m_text[m_position]))) {
            ++m_position;
        }
    }

    [[nodiscard]] std::string_view read_name() {
        const std::size_t start = m_position;
        while (m_position < m_text.size()) {
            const unsigned char c = static_cast<unsigned char>(m_text[m_position]);
            if (!std::isalnum(c) && c != '_' && c != '-' && c != ':' && c != '.') {
                break;
            }
            ++m_position;
        }
        return m_text.substr(start, m_position - start);
    }

    std::string_view m_text;
    std::size_t m_position{0};
};

struct TilesetSource {
    const detail::Json* json{nullptr};
    const XmlNode* xml{nullptr};
    u32 firstGid{1};
    std::filesystem::path baseDir;
};

} // namespace

class TilemapParser {
public:
    static std::expected<Tilemap, TilemapError> ParseJson(const std::string_view text,
                                                          const std::filesystem::path& sourcePath) {
        const detail::Json document = detail::Json::Parse(text);
        if (!document.isValid()) {
            return std::unexpected(TilemapError("TMJ: " + document.error()));
        }
        if (!document.isObject()) {
            return std::unexpected(TilemapError("TMJ: Wurzel muss ein Objekt sein"));
        }
        if (JsonBool(document.find("infinite"), false)) {
            return std::unexpected(
                TilemapError("TMJ: unendliche Karten werden nicht unterstuetzt"));
        }

        Tilemap map;
        map.m_width = JsonInt(document.find("width"));
        map.m_height = JsonInt(document.find("height"));
        map.m_tileWidth = JsonInt(document.find("tilewidth"));
        map.m_tileHeight = JsonInt(document.find("tileheight"));
        if (map.m_width <= 0 || map.m_height <= 0 || map.m_tileWidth <= 0 ||
            map.m_tileHeight <= 0) {
            return std::unexpected(TilemapError("TMJ: ungueltige Kartenmasse"));
        }

        const std::filesystem::path baseDir =
            sourcePath.empty() ? std::filesystem::current_path()
                               : std::filesystem::absolute(sourcePath).parent_path();

        const detail::Json* tilesets = document.find("tilesets");
        if (tilesets != nullptr && tilesets->isArray()) {
            for (i32 i = 0; i < tilesets->size(); ++i) {
                const detail::Json* tilesetJson = &tilesets->at(i);
                if (!tilesetJson->isObject()) {
                    return std::unexpected(TilemapError("TMJ: ungueltiger Tileset-Eintrag"));
                }
                const u32 firstGid = static_cast<u32>(JsonInt(tilesetJson->find("firstgid"), 1));
                const detail::Json* source = tilesetJson->find("source");
                if (source != nullptr && source->isString()) {
                    const std::filesystem::path tsjPath =
                        (baseDir / source->string()).lexically_normal();
                    try {
                        const std::string tsjText = ReadTextFile(tsjPath);
                        const detail::Json tsj = detail::Json::Parse(tsjText);
                        if (!tsj.isValid() || !tsj.isObject()) {
                            return std::unexpected(TilemapError(
                                "TMJ: externes Tileset ungueltig: " + tsjPath.string()));
                        }
                        if (auto result =
                                ParseTilesetJson(map, &tsj, firstGid, tsjPath.parent_path());
                            !result) {
                            return std::unexpected(std::move(result).error());
                        }
                    } catch (const std::exception& error) {
                        return std::unexpected(TilemapError(error.what()));
                    }
                } else {
                    if (auto result = ParseTilesetJson(map, tilesetJson, firstGid, baseDir);
                        !result) {
                        return std::unexpected(std::move(result).error());
                    }
                }
            }
        }

        const detail::Json* layers = document.find("layers");
        if (layers != nullptr && layers->isArray()) {
            for (i32 i = 0; i < layers->size(); ++i) {
                const detail::Json* layer = &layers->at(i);
                if (!layer->isObject()) {
                    continue;
                }
                const std::string type = JsonString(layer->find("type"));
                if (type == "tilelayer") {
                    if (auto result = ParseTileLayerJson(map, layer); !result) {
                        return std::unexpected(std::move(result).error());
                    }
                } else if (type == "objectgroup") {
                    if (auto result = ParseObjectLayerJson(map, layer); !result) {
                        return std::unexpected(std::move(result).error());
                    }
                }
            }
        }

        std::sort(map.m_tilesets.begin(), map.m_tilesets.end(),
                  [](const Tileset& a, const Tileset& b) { return a.firstGid < b.firstGid; });
        return map;
    }

    static std::expected<Tilemap, TilemapError> ParseXml(const std::string_view text,
                                                         const std::filesystem::path& sourcePath) {
        XmlNode root;
        try {
            root = XmlParser(text).parse();
        } catch (const std::exception& error) {
            return std::unexpected(TilemapError(error.what()));
        }
        if (root.name != "map") {
            return std::unexpected(TilemapError("TMX: Wurzel-Tag ist nicht <map>"));
        }
        if (root.attr("infinite", "0") != "0") {
            return std::unexpected(
                TilemapError("TMX: unendliche Karten werden nicht unterstuetzt"));
        }

        Tilemap map;
        auto parseInt = [](const std::string& value, const i32 fallback) {
            try {
                return std::stoi(value);
            } catch (...) {
                return fallback;
            }
        };

        map.m_width = parseInt(root.attr("width", "0"), 0);
        map.m_height = parseInt(root.attr("height", "0"), 0);
        map.m_tileWidth = parseInt(root.attr("tilewidth", "0"), 0);
        map.m_tileHeight = parseInt(root.attr("tileheight", "0"), 0);
        if (map.m_width <= 0 || map.m_height <= 0 || map.m_tileWidth <= 0 ||
            map.m_tileHeight <= 0) {
            return std::unexpected(TilemapError("TMX: ungueltige Kartenmasse"));
        }

        const std::filesystem::path baseDir =
            sourcePath.empty() ? std::filesystem::current_path()
                               : std::filesystem::absolute(sourcePath).parent_path();

        for (const XmlNode& node : root.children) {
            if (node.name == "tileset") {
                const u32 firstGid = static_cast<u32>(parseInt(node.attr("firstgid", "1"), 1));
                if (node.hasAttribute("source")) {
                    const std::filesystem::path tsxPath =
                        (baseDir / node.attr("source")).lexically_normal();
                    try {
                        const std::string tsxText = ReadTextFile(tsxPath);
                        const XmlNode tsx = XmlParser(tsxText).parse();
                        if (tsx.name != "tileset") {
                            return std::unexpected(TilemapError(
                                "TMX: externes Tileset ungueltig: " + tsxPath.string()));
                        }
                        if (auto result =
                                ParseTilesetXml(map, tsx, firstGid, tsxPath.parent_path());
                            !result) {
                            return std::unexpected(std::move(result).error());
                        }
                    } catch (const std::exception& error) {
                        return std::unexpected(TilemapError(error.what()));
                    }
                } else {
                    if (auto result = ParseTilesetXml(map, node, firstGid, baseDir); !result) {
                        return std::unexpected(std::move(result).error());
                    }
                }
            }
        }

        for (const XmlNode& node : root.children) {
            if (node.name == "layer") {
                if (auto result = ParseTileLayerXml(map, node); !result) {
                    return std::unexpected(std::move(result).error());
                }
            } else if (node.name == "objectgroup") {
                if (auto result = ParseObjectLayerXml(map, node); !result) {
                    return std::unexpected(std::move(result).error());
                }
            }
        }

        std::sort(map.m_tilesets.begin(), map.m_tilesets.end(),
                  [](const Tileset& a, const Tileset& b) { return a.firstGid < b.firstGid; });
        return map;
    }

private:
    static std::expected<void, TilemapError>
    ParseTilesetJson(Tilemap& map, const detail::Json* json, const u32 firstGid,
                     const std::filesystem::path& baseDir) {
        if (json == nullptr || !json->isObject()) {
            return std::unexpected(TilemapError("TMJ: Tileset ist kein Objekt"));
        }

        Tileset tileset;
        tileset.firstGid = firstGid;
        tileset.name = JsonString(json->find("name"));
        tileset.tileWidth = JsonInt(json->find("tilewidth"));
        tileset.tileHeight = JsonInt(json->find("tileheight"));
        tileset.columns = JsonInt(json->find("columns"));
        tileset.margin = JsonInt(json->find("margin"));
        tileset.spacing = JsonInt(json->find("spacing"));

        const detail::Json* image = json->find("image");
        if (image == nullptr || !image->isString()) {
            return std::unexpected(TilemapError("TMJ: Tileset ohne Bild"));
        }
        tileset.imagePath = (baseDir / image->string()).lexically_normal();
        auto loaded = ImageIO::TryLoad(tileset.imagePath);
        if (!loaded) {
            return std::unexpected(
                TilemapError("TMJ: Tileset-Bild: " + std::string(loaded.error().what())));
        }
        tileset.image = std::move(*loaded);

        if (tileset.tileWidth <= 0 || tileset.tileHeight <= 0) {
            return std::unexpected(TilemapError("TMJ: Tileset ohne Kachelmasse"));
        }
        if (tileset.columns <= 0) {
            const i32 usableWidth = tileset.image.getWidth() - tileset.margin * 2;
            tileset.columns =
                (usableWidth + tileset.spacing) / (tileset.tileWidth + tileset.spacing);
        }
        if (tileset.columns <= 0) {
            return std::unexpected(TilemapError("TMJ: Tileset ohne Spalten"));
        }

        const detail::Json* tileEntries = json->find("tiles");
        if (tileEntries != nullptr && tileEntries->isArray()) {
            for (i32 i = 0; i < tileEntries->size(); ++i) {
                const detail::Json* tile = &tileEntries->at(i);
                const i32 id = JsonInt(tile->find("id"), -1);
                if (id < 0) continue;

                const detail::Json* properties = tile->find("properties");
                if (properties != nullptr && properties->isArray()) {
                    auto& stored = tileset.tileProperties[static_cast<u32>(id)];
                    for (i32 propertyIndex = 0; propertyIndex < properties->size();
                         ++propertyIndex) {
                        const detail::Json* property = &properties->at(propertyIndex);
                        stored[JsonString(property->find("name"))] =
                            JsonValueAsString(property->find("value"));
                    }
                }

                const detail::Json* animation = tile->find("animation");
                if (animation == nullptr || !animation->isArray()) {
                    continue;
                }
                TileAnimation parsed;
                for (i32 frameIndex = 0; frameIndex < animation->size(); ++frameIndex) {
                    const detail::Json* frame = &animation->at(frameIndex);
                    const i32 frameId = JsonInt(frame->find("tileid"), -1);
                    const i32 durationMs = JsonInt(frame->find("duration"), 0);
                    if (frameId < 0)
                        continue;
                    parsed.frames.push_back(TileAnimationFrame{
                        static_cast<u32>(frameId), static_cast<f32>(durationMs) / 1000.0f});
                }
                if (!parsed.frames.empty()) {
                    tileset.animations.emplace(static_cast<u32>(id), std::move(parsed));
                }
            }
        }

        map.m_tilesets.push_back(std::move(tileset));
        return {};
    }

    static std::expected<void, TilemapError> ParseTileLayerJson(Tilemap& map,
                                                                const detail::Json* layer) {
        TileLayer parsed;
        parsed.name = JsonString(layer->find("name"));
        parsed.visible = JsonBool(layer->find("visible"), true);
        parsed.opacity = JsonFloat(layer->find("opacity"), 1.0f);
        parsed.offsetX = JsonFloat(layer->find("offsetx"));
        parsed.offsetY = JsonFloat(layer->find("offsety"));
        parsed.width = JsonInt(layer->find("width"), map.m_width);
        parsed.height = JsonInt(layer->find("height"), map.m_height);

        const detail::Json* data = layer->find("data");
        if (data == nullptr || !data->isArray()) {
            return std::unexpected(TilemapError("TMJ: Tile-Layer ohne Datenarray"));
        }
        parsed.gids.reserve(static_cast<std::size_t>(data->size()));
        for (i32 i = 0; i < data->size(); ++i) {
            parsed.gids.push_back(static_cast<u32>(data->at(i).number()));
        }
        map.m_layers.push_back(std::move(parsed));
        return {};
    }

    static std::expected<void, TilemapError> ParseObjectLayerJson(Tilemap& map,
                                                                  const detail::Json* layer) {
        const detail::Json* objects = layer->find("objects");
        if (objects == nullptr || !objects->isArray()) {
            return {};
        }
        for (i32 i = 0; i < objects->size(); ++i) {
            const detail::Json* object = &objects->at(i);
            TileObject parsed;
            parsed.name = JsonString(object->find("name"));
            parsed.type = JsonString(object->find("type"));
            parsed.layer = JsonString(layer->find("name"));
            parsed.position = vec2(JsonFloat(object->find("x")), JsonFloat(object->find("y")));
            parsed.size = vec2(JsonFloat(object->find("width")), JsonFloat(object->find("height")));
            parsed.gid = static_cast<u32>(JsonInt(object->find("gid")));
            parsed.visible = JsonBool(object->find("visible"), true);
            map.m_objects.push_back(std::move(parsed));
        }
        return {};
    }

    static std::expected<void, TilemapError> ParseTilesetXml(Tilemap& map, const XmlNode& node,
                                                             const u32 firstGid,
                                                             const std::filesystem::path& baseDir) {
        auto parseInt = [](const std::string& value, const i32 fallback) {
            try {
                return std::stoi(value);
            } catch (...) {
                return fallback;
            }
        };

        Tileset tileset;
        tileset.firstGid = firstGid;
        tileset.name = node.attr("name");
        tileset.tileWidth = parseInt(node.attr("tilewidth", "0"), 0);
        tileset.tileHeight = parseInt(node.attr("tileheight", "0"), 0);
        tileset.columns = parseInt(node.attr("columns", "0"), 0);
        tileset.margin = parseInt(node.attr("margin", "0"), 0);
        tileset.spacing = parseInt(node.attr("spacing", "0"), 0);

        const XmlNode* image = node.child("image");
        if (image == nullptr || image->attr("source").empty()) {
            return std::unexpected(TilemapError("TMX: Tileset ohne Bild"));
        }
        tileset.imagePath = (baseDir / image->attr("source")).lexically_normal();
        auto loaded = ImageIO::TryLoad(tileset.imagePath);
        if (!loaded) {
            return std::unexpected(
                TilemapError("TMX: Tileset-Bild: " + std::string(loaded.error().what())));
        }
        tileset.image = std::move(*loaded);

        if (tileset.tileWidth <= 0 || tileset.tileHeight <= 0) {
            return std::unexpected(TilemapError("TMX: Tileset ohne Kachelmasse"));
        }
        if (tileset.columns <= 0) {
            const i32 usableWidth = tileset.image.getWidth() - tileset.margin * 2;
            tileset.columns =
                (usableWidth + tileset.spacing) / (tileset.tileWidth + tileset.spacing);
        }

        for (const XmlNode& tile : node.children) {
            if (tile.name != "tile") {
                continue;
            }
            const i32 id = parseInt(tile.attr("id", "-1"), -1);
            if (id < 0) continue;

            if (const XmlNode* properties = tile.child("properties")) {
                auto& stored = tileset.tileProperties[static_cast<u32>(id)];
                for (const XmlNode& property : properties->children) {
                    if (property.name != "property") continue;
                    stored[property.attr("name")] = property.attr("value");
                }
            }

            const XmlNode* animation = tile.child("animation");
            if (animation == nullptr) {
                continue;
            }
            TileAnimation parsed;
            for (const XmlNode& frame : animation->children) {
                if (frame.name != "frame")
                    continue;
                const i32 frameId = parseInt(frame.attr("tileid", "-1"), -1);
                const i32 durationMs = parseInt(frame.attr("duration", "0"), 0);
                if (frameId < 0)
                    continue;
                parsed.frames.push_back(TileAnimationFrame{static_cast<u32>(frameId),
                                                           static_cast<f32>(durationMs) / 1000.0f});
            }
            if (!parsed.frames.empty()) {
                tileset.animations.emplace(static_cast<u32>(id), std::move(parsed));
            }
        }

        map.m_tilesets.push_back(std::move(tileset));
        return {};
    }

    static std::expected<void, TilemapError> ParseTileLayerXml(Tilemap& map, const XmlNode& node) {
        auto parseInt = [](const std::string& value, const i32 fallback) {
            try {
                return std::stoi(value);
            } catch (...) {
                return fallback;
            }
        };
        auto parseFloat = [](const std::string& value, const f32 fallback) {
            try {
                return std::stof(value);
            } catch (...) {
                return fallback;
            }
        };

        TileLayer layer;
        layer.name = node.attr("name");
        layer.visible = node.attr("visible", "1") != "0";
        layer.opacity = parseFloat(node.attr("opacity", "1"), 1.0f);
        layer.offsetX = parseFloat(node.attr("offsetx", "0"), 0.0f);
        layer.offsetY = parseFloat(node.attr("offsety", "0"), 0.0f);
        layer.width = parseInt(node.attr("width", "0"), map.m_width);
        layer.height = parseInt(node.attr("height", "0"), map.m_height);

        const XmlNode* data = node.child("data");
        if (data == nullptr || data->attr("encoding", "csv") != "csv") {
            return std::unexpected(TilemapError("TMX: nur CSV-Tile-Layer werden unterstuetzt"));
        }

        std::string_view text = data->text;
        std::size_t position = 0;
        while (position < text.size()) {
            while (position < text.size() &&
                   (std::isspace(static_cast<unsigned char>(text[position])) ||
                    text[position] == ',')) {
                ++position;
            }
            const std::size_t start = position;
            while (position < text.size() &&
                   std::isdigit(static_cast<unsigned char>(text[position]))) {
                ++position;
            }
            if (position == start) {
                break;
            }
            u32 value = 0;
            const auto result = std::from_chars(text.data() + start, text.data() + position, value);
            if (result.ec == std::errc()) {
                layer.gids.push_back(value);
            }
        }

        map.m_layers.push_back(std::move(layer));
        return {};
    }

    static std::expected<void, TilemapError> ParseObjectLayerXml(Tilemap& map,
                                                                 const XmlNode& node) {
        auto parseFloat = [](const std::string& value, const f32 fallback) {
            try {
                return std::stof(value);
            } catch (...) {
                return fallback;
            }
        };
        auto parseU32 = [](const std::string& value) -> u32 {
            try {
                return static_cast<u32>(std::stoul(value));
            } catch (...) {
                return 0;
            }
        };

        for (const XmlNode& object : node.children) {
            if (object.name != "object") {
                continue;
            }
            TileObject parsed;
            parsed.name = object.attr("name");
            parsed.type = object.attr("type", object.attr("class"));
            parsed.layer = node.attr("name");
            parsed.position = vec2(parseFloat(object.attr("x", "0"), 0.0f),
                                   parseFloat(object.attr("y", "0"), 0.0f));
            parsed.size = vec2(parseFloat(object.attr("width", "0"), 0.0f),
                               parseFloat(object.attr("height", "0"), 0.0f));
            parsed.gid = parseU32(object.attr("gid", "0"));
            parsed.visible = object.attr("visible", "1") != "0";
            map.m_objects.push_back(std::move(parsed));
        }
        return {};
    }
};

f32 TileAnimation::duration() const noexcept {
    f32 total = 0.0f;
    for (const TileAnimationFrame& frame : frames) {
        total += std::max(frame.duration, 0.0f);
    }
    return total;
}

u32 TileAnimation::tileAt(const f32 timeSeconds) const noexcept {
    if (frames.empty()) {
        return 0;
    }
    const f32 total = duration();
    if (total <= 0.0f) {
        return frames.front().tileId;
    }
    const f32 time = std::fmod(std::max(timeSeconds, 0.0f), total);
    f32 cursor = 0.0f;
    for (const TileAnimationFrame& frame : frames) {
        cursor += std::max(frame.duration, 0.0f);
        if (time < cursor) {
            return frame.tileId;
        }
    }
    return frames.back().tileId;
}

bool Tileset::containsGid(const u32 gid) const noexcept {
    return gid >= firstGid;
}

Rectangle Tileset::sourceRect(const u32 localId, const f32 timeSeconds) const noexcept {
    u32 drawId = localId;
    if (const auto found = animations.find(localId); found != animations.end()) {
        drawId = found->second.tileAt(timeSeconds);
    }
    if (columns <= 0 || tileWidth <= 0 || tileHeight <= 0) {
        return {};
    }
    const i32 column = static_cast<i32>(drawId % static_cast<u32>(columns));
    const i32 row = static_cast<i32>(drawId / static_cast<u32>(columns));
    return Rectangle{static_cast<f32>(margin + column * (tileWidth + spacing)),
                     static_cast<f32>(margin + row * (tileHeight + spacing)),
                     static_cast<f32>(tileWidth), static_cast<f32>(tileHeight)};
}

const Texture2d& Tileset::getTexture() const {
    if (!m_texture.isValid() && !image.isEmpty()) {
        m_texture = Texture2d::FromImage(image);
    }
    return m_texture;
}

std::expected<Tilemap, TilemapError> Tilemap::LoadFromFile(const std::filesystem::path& file) {
    try {
        const std::string text = ReadTextFile(file);
        const std::string extension = file.extension().string();
        if (extension == ".tmx" || extension == ".xml") {
            return TilemapParser::ParseXml(text, file);
        }
        return TilemapParser::ParseJson(text, file);
    } catch (const std::exception& error) {
        return std::unexpected(TilemapError(error.what()));
    }
}

std::expected<Tilemap, TilemapError>
Tilemap::LoadFromMemory(const std::string_view text, const std::filesystem::path& sourcePath) {
    const std::string extension = sourcePath.extension().string();
    if (extension == ".tmx" || extension == ".xml") {
        return TilemapParser::ParseXml(text, sourcePath);
    }
    if (extension == ".tmj" || extension == ".json") {
        return TilemapParser::ParseJson(text, sourcePath);
    }

    const auto firstNonSpace = text.find_first_not_of(" \t\r\n");
    if (firstNonSpace != std::string_view::npos && text[firstNonSpace] == '<') {
        return TilemapParser::ParseXml(text, sourcePath);
    }
    return TilemapParser::ParseJson(text, sourcePath);
}

void Tilemap::draw(const f32 timeSeconds, const Color tint) const {
    for (const TileLayer& layer : m_layers) {
        if (!layer.visible || layer.opacity <= 0.0f) {
            continue;
        }
        Color layerTint = tint;
        layerTint.a =
            static_cast<u8>(std::clamp(static_cast<f32>(tint.a) * layer.opacity, 0.0f, 255.0f));

        const i32 width = layer.width > 0 ? layer.width : m_width;
        const std::size_t count =
            std::min(layer.gids.size(), static_cast<std::size_t>(width) *
                                            static_cast<std::size_t>(std::max(layer.height, 0)));
        for (std::size_t index = 0; index < count; ++index) {
            const u32 gid = layer.gids[index] & 0x1FFFFFFFu;
            if (gid == 0) {
                continue;
            }

            const Tileset* tileset = nullptr;
            for (const Tileset& candidate : m_tilesets) {
                if (candidate.firstGid <= gid) {
                    tileset = &candidate;
                } else {
                    break;
                }
            }
            if (tileset == nullptr) {
                continue;
            }

            const Texture2d& texture = tileset->getTexture();
            if (!texture.isValid()) {
                continue;
            }

            const i32 x = static_cast<i32>(index % static_cast<std::size_t>(width));
            const i32 y = static_cast<i32>(index / static_cast<std::size_t>(width));
            const Rectangle source = tileset->sourceRect(gid - tileset->firstGid, timeSeconds);
            if (source.width <= 0.0f || source.height <= 0.0f) {
                continue;
            }
            const Rectangle destination{layer.offsetX + static_cast<f32>(x * m_tileWidth),
                                        layer.offsetY + static_cast<f32>(y * m_tileHeight),
                                        static_cast<f32>(m_tileWidth),
                                        static_cast<f32>(m_tileHeight)};
            DrawTexture(texture, source, destination, vec2(0.0f), 0.0f, layerTint);
        }
    }
}

} // namespace sgl
