#include "bson_check.h"

#include <string>

namespace apex {
namespace {

int32_t readLe32(const std::vector<uint8_t>& b, size_t pos) {
    uint32_t v = uint32_t(b[pos]) | (uint32_t(b[pos + 1]) << 8) |
                 (uint32_t(b[pos + 2]) << 16) | (uint32_t(b[pos + 3]) << 24);
    return static_cast<int32_t>(v);
}

}

bool isWaydBson(const std::vector<uint8_t>& bytes) {
    if (bytes.size() < 15) return false;
    int32_t docLen = readLe32(bytes, 0);
    if (docLen < 15 || size_t(docLen) > bytes.size()) return false;
    size_t pos = 4;
    uint8_t elemType = bytes[pos++];
    size_t nameStart = pos;
    while (pos < bytes.size() && bytes[pos] != 0) ++pos;
    if (pos >= bytes.size()) return false;
    std::string name(reinterpret_cast<const char*>(bytes.data() + nameStart), pos - nameStart);
    if (name != "Type" || elemType != 0x02) return false;
    ++pos;
    if (pos + 4 > bytes.size()) return false;
    int32_t slen = readLe32(bytes, pos);
    pos += 4;
    if (slen != 5 || pos + 5 > bytes.size()) return false;
    return bytes[pos] == 'W' && bytes[pos + 1] == 'A' && bytes[pos + 2] == 'Y' &&
           bytes[pos + 3] == 'D' && bytes[pos + 4] == 0;
}

}
