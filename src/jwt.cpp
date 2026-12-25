#include "jwt.h"

#include "json_utils.h"

namespace apex {
namespace {

int b64Val(char c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '-') return 62;
    if (c == '_') return 63;
    return -1;
}

std::string base64UrlDecode(const std::string& in) {
    std::string out;
    int acc = 0;
    int bits = 0;
    for (char c : in) {
        if (c == '=') break;
        int v = b64Val(c);
        if (v < 0) return std::string();
        acc = (acc << 6) | v;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out.push_back(char((acc >> bits) & 0xFF));
        }
    }
    return out;
}

}

std::string jwtFieldString(const std::string& token, const std::string& field) {
    size_t first = token.find('.');
    if (first == std::string::npos) return std::string();
    size_t second = token.find('.', first + 1);
    if (second == std::string::npos) return std::string();
    std::string payloadJson = base64UrlDecode(token.substr(first + 1, second - first - 1));
    std::string out;
    if (payloadJson.empty() || !jsonStringField(payloadJson, field, out)) return std::string();
    return out;
}

}
