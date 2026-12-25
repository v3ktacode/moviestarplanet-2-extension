#include "json_utils.h"

namespace apex {
namespace {

void skipWs(const std::string& s, size_t& pos) {
    while (pos < s.size() && (s[pos] == ' ' || s[pos] == '\t' || s[pos] == '\n' || s[pos] == '\r')) ++pos;
}

bool parseJsonString(const std::string& s, size_t& pos, std::string& out) {
    if (pos >= s.size() || s[pos] != '"') return false;
    ++pos;
    out.clear();
    while (pos < s.size()) {
        char c = s[pos++];
        if (c == '"') return true;
        if (c == '\\') {
            if (pos >= s.size()) return false;
            char e = s[pos++];
            switch (e) {
                case 'n': out.push_back('\n'); break;
                case 't': out.push_back('\t'); break;
                case 'r': out.push_back('\r'); break;
                case 'b': out.push_back('\b'); break;
                case 'f': out.push_back('\f'); break;
                case 'u': {
                    if (pos + 4 > s.size()) return false;
                    unsigned code = 0;
                    for (int i = 0; i < 4; ++i) {
                        char h = s[pos++];
                        code <<= 4;
                        if (h >= '0' && h <= '9') code |= unsigned(h - '0');
                        else if (h >= 'a' && h <= 'f') code |= unsigned(h - 'a' + 10);
                        else if (h >= 'A' && h <= 'F') code |= unsigned(h - 'A' + 10);
                        else return false;
                    }
                    out.push_back(code < 0x80 ? char(code) : '?');
                    break;
                }
                default: out.push_back(e); break;
            }
            continue;
        }
        out.push_back(c);
    }
    return false;
}

bool fieldValueAt(const std::string& s, size_t afterFieldName, std::string& out) {
    size_t pos = afterFieldName;
    skipWs(s, pos);
    if (pos >= s.size() || s[pos] != ':') return false;
    ++pos;
    skipWs(s, pos);
    return parseJsonString(s, pos, out);
}

}

bool jsonStringField(const std::string& json, const std::string& field, std::string& out) {
    std::string needle = "\"" + field + "\"";
    size_t pos = json.find(needle);
    if (pos == std::string::npos) return false;
    return fieldValueAt(json, pos + needle.size(), out);
}

bool jsonTopLevelField(const std::string& json, const std::string& parent,
                       const std::string& field, std::string& out) {
    std::string parentNeedle = "\"" + parent + "\"";
    size_t ppos = json.find(parentNeedle);
    if (ppos == std::string::npos) return false;
    size_t pos = ppos + parentNeedle.size();
    skipWs(json, pos);
    if (pos >= json.size() || json[pos] != ':') return false;
    ++pos;
    skipWs(json, pos);
    if (pos >= json.size() || json[pos] != '{') return false;
    size_t objStart = pos;
    std::string needle = "\"" + field + "\"";
    int depth = 0;
    bool inStr = false;
    bool esc = false;
    for (size_t i = objStart; i < json.size(); ++i) {
        char c = json[i];
        if (inStr) {
            if (esc) esc = false;
            else if (c == '\\') esc = true;
            else if (c == '"') inStr = false;
            continue;
        }
        if (c == '"') {
            if (depth == 1 && json.compare(i, needle.size(), needle) == 0) {
                return fieldValueAt(json, i + needle.size(), out);
            }
            inStr = true;
            continue;
        }
        if (c == '{') ++depth;
        else if (c == '}') {
            --depth;
            if (depth == 0) return false;
        }
    }
    return false;
}

}
