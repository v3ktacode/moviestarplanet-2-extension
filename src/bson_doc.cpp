#include "bson_doc.h"

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace apex {
namespace {

bool readLe32(const uint8_t* p, size_t avail, int32_t& out) {
    if (avail < 4) return false;
    uint32_t v = uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) |
                 (uint32_t(p[3]) << 24);
    out = static_cast<int32_t>(v);
    return true;
}

void writeLe32(uint8_t* p, int32_t v) {
    uint32_t u = static_cast<uint32_t>(v);
    p[0] = uint8_t(u & 0xFF);
    p[1] = uint8_t((u >> 8) & 0xFF);
    p[2] = uint8_t((u >> 16) & 0xFF);
    p[3] = uint8_t((u >> 24) & 0xFF);
}

void appendLe32(std::vector<uint8_t>& out, int32_t v) {
    uint32_t u = static_cast<uint32_t>(v);
    out.push_back(uint8_t(u & 0xFF));
    out.push_back(uint8_t((u >> 8) & 0xFF));
    out.push_back(uint8_t((u >> 16) & 0xFF));
    out.push_back(uint8_t((u >> 24) & 0xFF));
}

bool readCString(const uint8_t* p, size_t avail, std::string& out, size_t& used) {
    size_t i = 0;
    while (i < avail && p[i] != 0) ++i;
    if (i >= avail) return false;
    out.assign(reinterpret_cast<const char*>(p), i);
    used = i + 1;
    return true;
}

bool skipString(const uint8_t* p, size_t avail, size_t& used) {
    int32_t len = 0;
    if (!readLe32(p, avail, len) || len < 1) return false;
    if (avail < 4 + size_t(len)) return false;
    used = 4 + size_t(len);
    return true;
}

bool skipValue(uint8_t type, const uint8_t* p, size_t avail, size_t& used) {
    switch (type) {
        case 0x01:
        case 0x09:
        case 0x11:
        case 0x12:
            if (avail < 8) return false;
            used = 8;
            return true;
        case 0x02:
        case 0x0D:
        case 0x0E:
            return skipString(p, avail, used);
        case 0x03:
        case 0x04: {
            int32_t len = 0;
            if (!readLe32(p, avail, len) || len < 5) return false;
            if (avail < size_t(len)) return false;
            if (p[size_t(len) - 1] != 0) return false;
            used = size_t(len);
            return true;
        }
        case 0x05: {
            int32_t len = 0;
            if (!readLe32(p, avail, len) || len < 0) return false;
            if (avail < 5 + size_t(len)) return false;
            used = 5 + size_t(len);
            return true;
        }
        case 0x06:
        case 0x0A:
        case 0x7F:
        case 0xFF:
            used = 0;
            return true;
        case 0x07:
            if (avail < 12) return false;
            used = 12;
            return true;
        case 0x08:
            if (avail < 1) return false;
            used = 1;
            return true;
        case 0x0B: {
            std::string tmp;
            size_t u1 = 0, u2 = 0;
            if (!readCString(p, avail, tmp, u1)) return false;
            if (!readCString(p + u1, avail - u1, tmp, u2)) return false;
            used = u1 + u2;
            return true;
        }
        case 0x0C: {
            size_t u = 0;
            if (!skipString(p, avail, u)) return false;
            if (avail < u + 12) return false;
            used = u + 12;
            return true;
        }
        case 0x10:
            if (avail < 4) return false;
            used = 4;
            return true;
        case 0x13:
            if (avail < 16) return false;
            used = 16;
            return true;
        default:
            return false;
    }
}

bool readBsonString(const uint8_t* p, size_t avail, std::string& out, size_t& used) {
    int32_t len = 0;
    if (!readLe32(p, avail, len) || len < 1) return false;
    if (avail < 4 + size_t(len)) return false;
    size_t contentLen = size_t(len);
    if (contentLen > 0 && p[4 + contentLen - 1] == 0) contentLen -= 1;
    out.assign(reinterpret_cast<const char*>(p + 4), contentLen);
    used = 4 + size_t(len);
    return true;
}

bool validDocSize(const std::vector<uint8_t>& bytes, size_t& docSize) {
    if (bytes.size() < 5) return false;
    int32_t len = 0;
    if (!readLe32(bytes.data(), bytes.size(), len) || len < 5) return false;
    if (size_t(len) > bytes.size()) return false;
    if (bytes[size_t(len) - 1] != 0) return false;
    docSize = size_t(len);
    return true;
}

struct ElementInfo {
    uint8_t type = 0;
    std::string name;
    size_t elemStart = 0;
    size_t valueStart = 0;
    size_t elemEnd = 0;
};

bool parseElementAt(const uint8_t* doc, size_t docSize, size_t pos, ElementInfo& info) {
    if (pos + 1 >= docSize) return false;
    info.type = doc[pos];
    info.elemStart = pos;
    std::string name;
    size_t nameUsed = 0;
    if (!readCString(doc + pos + 1, docSize - pos - 1, name, nameUsed)) return false;
    info.name = name;
    info.valueStart = pos + 1 + nameUsed;
    size_t used = 0;
    if (!skipValue(info.type, doc + info.valueStart, docSize - info.valueStart, used)) return false;
    info.elemEnd = info.valueStart + used;
    return info.elemEnd <= docSize - 1;
}

bool findElement(const uint8_t* doc, size_t docSize, const std::string& name, ElementInfo& info) {
    size_t pos = 4;
    while (pos + 1 < docSize) {
        if (doc[pos] == 0) break;
        ElementInfo cur;
        if (!parseElementAt(doc, docSize, pos, cur)) return false;
        if (cur.name == name) {
            info = cur;
            return true;
        }
        pos = cur.elemEnd;
    }
    return false;
}


std::vector<uint8_t> makeStringElement(const std::string& name, const std::string& value);

std::vector<uint8_t> makeArrayWithText(const std::string& text) {
    std::vector<uint8_t> elem = makeStringElement("0", text);
    std::vector<uint8_t> doc;
    appendLe32(doc, static_cast<int32_t>(4 + elem.size() + 1));
    doc.insert(doc.end(), elem.begin(), elem.end());
    doc.push_back(0);
    return doc;
}

void appendName(std::vector<uint8_t>& out, const std::string& name) {
    out.insert(out.end(), name.begin(), name.end());
    out.push_back(0);
}

std::vector<uint8_t> makeStringElement(const std::string& name, const std::string& value) {
    std::vector<uint8_t> out;
    out.push_back(0x02);
    appendName(out, name);
    appendLe32(out, static_cast<int32_t>(value.size() + 1));
    out.insert(out.end(), value.begin(), value.end());
    out.push_back(0);
    return out;
}

std::vector<uint8_t> makeNullElement(const std::string& name) {
    std::vector<uint8_t> out;
    out.push_back(0x0A);
    appendName(out, name);
    return out;
}

std::vector<uint8_t> makeBinaryElement(const std::string& name, const std::vector<uint8_t>& data) {
    std::vector<uint8_t> out;
    out.push_back(0x05);
    appendName(out, name);
    appendLe32(out, static_cast<int32_t>(data.size()));
    out.push_back(0);
    out.insert(out.end(), data.begin(), data.end());
    return out;
}

std::vector<uint8_t> makeDocElement(uint8_t type, const std::string& name,
                                    const std::vector<uint8_t>& doc) {
    std::vector<uint8_t> out;
    out.push_back(type);
    appendName(out, name);
    out.insert(out.end(), doc.begin(), doc.end());
    return out;
}

std::vector<uint8_t> makeDocument(const std::vector<std::vector<uint8_t>>& elems) {
    size_t total = 4 + 1;
    for (const auto& e : elems) total += e.size();
    std::vector<uint8_t> out;
    appendLe32(out, static_cast<int32_t>(total));
    for (const auto& e : elems) out.insert(out.end(), e.begin(), e.end());
    out.push_back(0);
    return out;
}

}

bool bsonFirstText(const std::vector<uint8_t>& doc, std::string& out) {
    out.clear();
    size_t docSize = 0;
    if (!validDocSize(doc, docSize)) return false;
    ElementInfo info;
    if (!findElement(doc.data(), docSize, "Texts", info)) return false;
    if (info.type != 0x04) return false;
    const uint8_t* arr = doc.data() + info.valueStart;
    size_t arrSize = info.elemEnd - info.valueStart;
    if (arrSize < 5) return false;
    ElementInfo first;
    if (!parseElementAt(arr, arrSize, 4, first)) return false;
    if (first.type != 0x02) return false;
    size_t used = 0;
    return readBsonString(arr + first.valueStart, arrSize - first.valueStart, out, used);
}

bool bsonReplaceFirstText(const std::vector<uint8_t>& doc, const std::string& text,
                          std::vector<uint8_t>& out) {
    out.clear();
    size_t docSize = 0;
    if (!validDocSize(doc, docSize)) return false;
    const uint8_t* data = doc.data();
    ElementInfo info;
    bool found = findElement(data, docSize, "Texts", info);
    if (!found) {
        std::vector<uint8_t> textsElem = makeDocElement(0x04, "Texts", makeArrayWithText(text));
        out.assign(data, data + docSize - 1);
        out.insert(out.end(), textsElem.begin(), textsElem.end());
        out.push_back(0);
        writeLe32(out.data(), static_cast<int32_t>(docSize + textsElem.size()));
        return true;
    }
    if (info.type != 0x04) {
        std::vector<uint8_t> textsElem = makeDocElement(0x04, "Texts", makeArrayWithText(text));
        int32_t delta = static_cast<int32_t>(textsElem.size()) -
                        static_cast<int32_t>(info.elemEnd - info.elemStart);
        out.assign(data, data + info.elemStart);
        out.insert(out.end(), textsElem.begin(), textsElem.end());
        out.insert(out.end(), data + info.elemEnd, data + docSize);
        writeLe32(out.data(), static_cast<int32_t>(static_cast<int32_t>(docSize) + delta));
        return true;
    }
    size_t arrStart = info.valueStart;
    int32_t arrLen = 0;
    if (!readLe32(data + arrStart, docSize - arrStart, arrLen) || arrLen < 5) return false;
    size_t arrSize = size_t(arrLen);
    if (arrStart + arrSize > docSize) return false;
    if (arrSize <= 5) {
        std::vector<uint8_t> elem = makeStringElement("0", text);
        size_t insertPos = arrStart + arrSize - 1;
        out.assign(data, data + insertPos);
        out.insert(out.end(), elem.begin(), elem.end());
        out.insert(out.end(), data + insertPos, data + docSize);
        writeLe32(out.data(), static_cast<int32_t>(docSize + elem.size()));
        writeLe32(out.data() + arrStart, static_cast<int32_t>(arrSize + elem.size()));
        return true;
    }
    ElementInfo first;
    if (!parseElementAt(data + arrStart, arrSize, 4, first)) return false;
    size_t absStart = arrStart + first.elemStart;
    size_t absEnd = arrStart + first.elemEnd;
    std::vector<uint8_t> elem = makeStringElement(first.name, text);
    int32_t delta = static_cast<int32_t>(elem.size()) -
                    static_cast<int32_t>(absEnd - absStart);
    out.assign(data, data + absStart);
    out.insert(out.end(), elem.begin(), elem.end());
    out.insert(out.end(), data + absEnd, data + docSize);
    writeLe32(out.data(), static_cast<int32_t>(static_cast<int32_t>(docSize) + delta));
    writeLe32(out.data() + arrStart, static_cast<int32_t>(arrLen + delta));
    return true;
}

std::vector<uint8_t> bsonBuildWayd(const std::vector<uint8_t>& inner, const std::string& privacy) {
    std::vector<uint8_t> resourceDoc = makeDocument({
        makeBinaryElement("data", inner),
        makeStringElement("extension", ""),
        makeStringElement("resourceType", "PgcV1"),
    });
    std::vector<uint8_t> resourcesArray = makeDocument({
        makeDocElement(0x03, "0", resourceDoc),
    });
    return makeDocument({
        makeDocElement(0x04, "Resources", resourcesArray),
        makeNullElement("DefaultSnapshotType"),
        makeNullElement("ParticipantIds"),
        makeStringElement("PrivacyStatus", privacy.empty() ? "Public" : privacy),
        makeNullElement("Title"),
        makeStringElement("Type", "WAYD"),
    });
}

}
