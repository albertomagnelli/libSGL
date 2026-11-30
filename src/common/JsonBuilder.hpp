#pragma once

// ─────────────────────────────────────────────────────────────────────────────
// sgl · JsonBuilder (intern)
//
// Minimaler JSON-Writer fuer Serialisierung. Bewusst kompakt (eine Zeile),
// deterministisch und ohne externe Abhaengigkeit.
// ─────────────────────────────────────────────────────────────────────────────

#include <cstdint>
#include <iomanip>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace sgl::detail {

class JsonBuilder {
public:
    JsonBuilder() = default;

    static JsonBuilder Object() {
        JsonBuilder value;
        value.m_type = Type::Object;
        return value;
    }
    static JsonBuilder Array() {
        JsonBuilder value;
        value.m_type = Type::Array;
        return value;
    }
    static JsonBuilder String(std::string text) {
        JsonBuilder value;
        value.m_type = Type::String;
        value.m_string = std::move(text);
        return value;
    }
    static JsonBuilder Number(const f64 number) {
        JsonBuilder value;
        value.m_type = Type::Number;
        value.m_number = number;
        return value;
    }
    static JsonBuilder Integer(const i64 number) {
        JsonBuilder value;
        value.m_type = Type::Number;
        value.m_number = static_cast<f64>(number);
        value.m_integer = true;
        return value;
    }
    static JsonBuilder Boolean(const bool boolean) {
        JsonBuilder value;
        value.m_type = Type::Bool;
        value.m_boolean = boolean;
        return value;
    }

    JsonBuilder& set(std::string key, JsonBuilder value) {
        m_members.emplace_back(std::move(key), std::move(value));
        return *this;
    }
    JsonBuilder& push(JsonBuilder value) {
        m_elements.push_back(std::move(value));
        return *this;
    }

    [[nodiscard]] std::string dump() const { return Dump(); }

private:
    enum class Type { Null, Bool, Number, String, Array, Object };

    static std::string Escape(const std::string_view text) {
        std::string escaped;
        escaped.reserve(text.size());
        for (const char ch : text) {
            switch (ch) {
            case '"': escaped += "\\\""; break;
            case '\\': escaped += "\\\\"; break;
            case '\b': escaped += "\\b"; break;
            case '\f': escaped += "\\f"; break;
            case '\n': escaped += "\\n"; break;
            case '\r': escaped += "\\r"; break;
            case '\t': escaped += "\\t"; break;
            default:
                if (static_cast<unsigned char>(ch) < 0x20) {
                    char buffer[7];
                    std::snprintf(buffer, sizeof(buffer), "\\u%04x",
                                  static_cast<unsigned>(static_cast<unsigned char>(ch)));
                    escaped += buffer;
                } else {
                    escaped += ch;
                }
                break;
            }
        }
        return escaped;
    }

    [[nodiscard]] std::string Dump() const {
        switch (m_type) {
        case Type::Null: return "null";
        case Type::Bool: return m_boolean ? "true" : "false";
        case Type::Number: {
            if (m_integer) return std::to_string(static_cast<i64>(m_number));
            std::ostringstream stream;
            stream << std::setprecision(9) << m_number;
            return stream.str();
        }
        case Type::String: return "\"" + Escape(m_string) + "\"";
        case Type::Array: {
            std::string out = "[";
            for (std::size_t i = 0; i < m_elements.size(); ++i) {
                if (i != 0) out += ',';
                out += m_elements[i].Dump();
            }
            out += ']';
            return out;
        }
        case Type::Object: {
            std::string out = "{";
            for (std::size_t i = 0; i < m_members.size(); ++i) {
                if (i != 0) out += ',';
                out += "\"" + Escape(m_members[i].first) + "\":" + m_members[i].second.Dump();
            }
            out += '}';
            return out;
        }
        }
        return "null";
    }

    Type m_type{Type::Null};
    bool m_boolean{false};
    f64  m_number{0.0};
    bool m_integer{false};
    std::string m_string;
    std::vector<std::pair<std::string, JsonBuilder>> m_members;
    std::vector<JsonBuilder> m_elements;
};

}  // namespace sgl::detail
