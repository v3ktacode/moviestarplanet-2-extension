#include "json_value.h"

#include <cctype>
#include <cstdio>
#include <cstdlib>

namespace apex {

const JsonValue* JsonValue::find(const std::string& key) const {
    if (type != Type::Object) return nullptr;
    for (const auto& kv : objectValue) {
        if (kv.first == key) return &kv.second;
    }
    return nullptr;
}

std::string JsonValue::asString(const std::string& fallback) const {
    return type == Type::String ? stringValue : fallback;
}

int JsonValue::asInt(int fallback) const {
    return type == Type::Number ? static_cast<int>(numberValue) : fallback;
}

JsonValue* JsonValue::findMutable(const std::string& key) {
    if (type != Type::Object) return nullptr;
    for (auto& kv : objectValue) {
        if (kv.first == key) return &kv.second;
    }
    return nullptr;
}

void JsonValue::setField(const std::string& key, JsonValue value) {
    if (type != Type::Object) return;
    for (auto& kv : objectValue) {
        if (kv.first == key) {
            kv.second = value;
            return;
        }
    }
    objectValue.push_back({key, value});
}

namespace {

struct Parser {
    const std::string& s;
    size_t pos = 0;

    explicit Parser(const std::string& text) : s(text) {}

    void skipWs() {
        while (pos < s.size() && std::isspace(static_cast<unsigned char>(s[pos]))) ++pos;
    }

    bool consume(char c) {
        skipWs();
        if (pos < s.size() && s[pos] == c) {
            ++pos;
            return true;
        }
        return false;
    }

    static void appendUtf8(std::string& out, unsigned cp) {
        if (cp < 0x80) {
            out.push_back(static_cast<char>(cp));
        } else if (cp < 0x800) {
            out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else {
            out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
    }

    bool parseHex4(unsigned& out) {
        if (pos + 4 > s.size()) return false;
        out = 0;
        for (int i = 0; i < 4; ++i) {
            char h = s[pos++];
            out <<= 4;
            if (h >= '0' && h <= '9') out |= static_cast<unsigned>(h - '0');
            else if (h >= 'a' && h <= 'f') out |= static_cast<unsigned>(h - 'a' + 10);
            else if (h >= 'A' && h <= 'F') out |= static_cast<unsigned>(h - 'A' + 10);
            else return false;
        }
        return true;
    }

    bool parseStringRaw(std::string& out) {
        if (pos >= s.size() || s[pos] != '"') return false;
        ++pos;
        out.clear();
        while (pos < s.size()) {
            char c = s[pos++];
            if (c == '"') return true;
            if (c != '\\') {
                out.push_back(c);
                continue;
            }
            if (pos >= s.size()) return false;
            char e = s[pos++];
            switch (e) {
                case 'n': out.push_back('\n'); break;
                case 't': out.push_back('\t'); break;
                case 'r': out.push_back('\r'); break;
                case 'b': out.push_back('\b'); break;
                case 'f': out.push_back('\f'); break;
                case 'u': {
                    unsigned cp = 0;
                    if (!parseHex4(cp)) return false;
                    if (cp >= 0xD800 && cp <= 0xDBFF && pos + 1 < s.size() && s[pos] == '\\' && s[pos + 1] == 'u') {
                        size_t save = pos;
                        pos += 2;
                        unsigned lo = 0;
                        if (parseHex4(lo) && lo >= 0xDC00 && lo <= 0xDFFF) {
                            cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                        } else {
                            pos = save;
                        }
                    }
                    appendUtf8(out, cp);
                    break;
                }
                default: out.push_back(e); break;
            }
        }
        return false;
    }

    bool parseLiteral(const char* word) {
        size_t start = pos;
        for (size_t i = 0; word[i] != '\0'; ++i) {
            if (pos + i >= s.size() || s[pos + i] != word[i]) {
                pos = start;
                return false;
            }
        }
        pos += std::char_traits<char>::length(word);
        return true;
    }

    bool parseValue(JsonValue& out) {
        skipWs();
        if (pos >= s.size()) return false;
        char c = s[pos];
        if (c == '{') {
            ++pos;
            out.type = JsonValue::Type::Object;
            out.objectValue.clear();
            if (consume('}')) return true;
            while (true) {
                skipWs();
                std::string key;
                if (!parseStringRaw(key)) return false;
                if (!consume(':')) return false;
                JsonValue child;
                if (!parseValue(child)) return false;
                out.objectValue.push_back({key, child});
                if (consume('}')) return true;
                if (!consume(',')) return false;
            }
        }
        if (c == '[') {
            ++pos;
            out.type = JsonValue::Type::Array;
            out.arrayValue.clear();
            if (consume(']')) return true;
            while (true) {
                JsonValue child;
                if (!parseValue(child)) return false;
                out.arrayValue.push_back(child);
                if (consume(']')) return true;
                if (!consume(',')) return false;
            }
        }
        if (c == '"') {
            out.type = JsonValue::Type::String;
            return parseStringRaw(out.stringValue);
        }
        if (c == 't') {
            if (!parseLiteral("true")) return false;
            out.type = JsonValue::Type::Bool;
            out.boolValue = true;
            return true;
        }
        if (c == 'f') {
            if (!parseLiteral("false")) return false;
            out.type = JsonValue::Type::Bool;
            out.boolValue = false;
            return true;
        }
        if (c == 'n') {
            if (!parseLiteral("null")) return false;
            out.type = JsonValue::Type::Null;
            return true;
        }
        const char* begin = s.c_str() + pos;
        size_t numStart = pos;
        char* endPtr = nullptr;
        double v = std::strtod(begin, &endPtr);
        if (endPtr == begin) return false;
        pos += static_cast<size_t>(endPtr - begin);
        out.type = JsonValue::Type::Number;
        out.numberValue = v;
        out.numberRaw = s.substr(numStart, pos - numStart);
        return true;
    }
};

}

namespace {

void writeJsonString(std::string& out, const std::string& value) {
    static const char* hex = "0123456789abcdef";
    out.push_back('"');
    for (unsigned char ch : value) {
        switch (ch) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (ch < 0x20) {
                    out += "\\u00";
                    out.push_back(hex[(ch >> 4) & 0xF]);
                    out.push_back(hex[ch & 0xF]);
                } else {
                    out.push_back(static_cast<char>(ch));
                }
                break;
        }
    }
    out.push_back('"');
}

bool writeJsonValue(std::string& out, const JsonValue& value, int depth) {
    if (depth > 512) return false;
    switch (value.type) {
        case JsonValue::Type::Null:
            out += "null";
            return true;
        case JsonValue::Type::Bool:
            out += value.boolValue ? "true" : "false";
            return true;
        case JsonValue::Type::Number:
            if (!value.numberRaw.empty()) {
                out += value.numberRaw;
                return true;
            }
            char buf[64];
            std::snprintf(buf, sizeof(buf), "%.17g", value.numberValue);
            out += buf;
            return true;
        case JsonValue::Type::String:
            writeJsonString(out, value.stringValue);
            return true;
        case JsonValue::Type::Array:
            out.push_back('[');
            for (size_t i = 0; i < value.arrayValue.size(); ++i) {
                if (i > 0) out.push_back(',');
                if (!writeJsonValue(out, value.arrayValue[i], depth + 1)) return false;
            }
            out.push_back(']');
            return true;
        case JsonValue::Type::Object:
            out.push_back('{');
            for (size_t i = 0; i < value.objectValue.size(); ++i) {
                if (i > 0) out.push_back(',');
                writeJsonString(out, value.objectValue[i].first);
                out.push_back(':');
                if (!writeJsonValue(out, value.objectValue[i].second, depth + 1)) return false;
            }
            out.push_back('}');
            return true;
    }
    return false;
}

}

bool parseJson(const std::string& text, JsonValue& out) {
    Parser parser(text);
    JsonValue value;
    if (!parser.parseValue(value)) return false;
    parser.skipWs();
    if (parser.pos != text.size()) return false;
    out = value;
    return true;
}

bool stringifyJson(const JsonValue& value, std::string& out) {
    out.clear();
    return writeJsonValue(out, value, 0);
}

}
