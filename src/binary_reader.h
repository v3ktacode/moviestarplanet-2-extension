#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace apex {

struct Reader {
    const uint8_t* data = nullptr;
    size_t size = 0;
    size_t pos = 0;
    bool littleEndian = true;

    Reader() = default;
    Reader(const uint8_t* d, size_t s, bool le = true) : data(d), size(s), pos(0), littleEndian(le) {}

    size_t remaining() const { return (pos <= size) ? (size - pos) : 0; }
    bool eof() const { return pos >= size; }

    void ensure(size_t n) const {
        if (pos + n > size) {

        }
    }
    void seek(size_t p) { pos = p; }
    size_t tell() const { return pos; }
    void align(size_t alignment = 4) {
        if (alignment == 0) return;
        size_t rem = pos % alignment;
        if (rem != 0) pos += (alignment - rem);
    }

    uint8_t readU8() {
        if (pos >= size) return 0;
        return data[pos++];
    }
    int8_t readI8() { return (int8_t)readU8(); }
    bool readBool() { return readU8() != 0; }

    uint16_t readU16() {
        if (pos + 2 > size) { pos = size; return 0; }
        if (littleEndian) {
            uint16_t v = (uint16_t)(data[pos] | (data[pos + 1] << 8));
            pos += 2; return v;
        } else {
            uint16_t v = (uint16_t)((data[pos] << 8) | data[pos + 1]);
            pos += 2; return v;
        }
    }
    int16_t readI16() { return (int16_t)readU16(); }

    uint32_t readU32() {
        if (pos + 4 > size) { pos = size; return 0; }
        uint32_t v;
        if (littleEndian) {
            v = (uint32_t)data[pos] | ((uint32_t)data[pos + 1] << 8) |
                ((uint32_t)data[pos + 2] << 16) | ((uint32_t)data[pos + 3] << 24);
        } else {
            v = ((uint32_t)data[pos] << 24) | ((uint32_t)data[pos + 1] << 16) |
                ((uint32_t)data[pos + 2] << 8) | (uint32_t)data[pos + 3];
        }
        pos += 4; return v;
    }
    int32_t readI32() { return (int32_t)readU32(); }

    uint64_t readU64() {
        if (pos + 8 > size) { pos = size; return 0; }
        uint64_t v;
        if (littleEndian) {
            v = (uint64_t)data[pos] | ((uint64_t)data[pos + 1] << 8) |
                ((uint64_t)data[pos + 2] << 16) | ((uint64_t)data[pos + 3] << 24) |
                ((uint64_t)data[pos + 4] << 32) | ((uint64_t)data[pos + 5] << 40) |
                ((uint64_t)data[pos + 6] << 48) | ((uint64_t)data[pos + 7] << 56);
        } else {
            v = ((uint64_t)data[pos] << 56) | ((uint64_t)data[pos + 1] << 48) |
                ((uint64_t)data[pos + 2] << 40) | ((uint64_t)data[pos + 3] << 32) |
                ((uint64_t)data[pos + 4] << 24) | ((uint64_t)data[pos + 5] << 16) |
                ((uint64_t)data[pos + 6] << 8) | (uint64_t)data[pos + 7];
        }
        pos += 8; return v;
    }
    int64_t readI64() { return (int64_t)readU64(); }

    float readFloat() {
        uint32_t u = readU32();
        float f; std::memcpy(&f, &u, 4); return f;
    }
    double readDouble() {
        uint64_t u = readU64();
        double d; std::memcpy(&d, &u, 8); return d;
    }

    std::vector<uint8_t> readBytes(size_t n) {
        std::vector<uint8_t> out;
        if (pos >= size) return out;
        size_t avail = size - pos;
        size_t take = std::min(n, avail);
        out.assign(data + pos, data + pos + take);
        pos += take;
        return out;
    }
    void skipBytes(size_t n) { pos = std::min(size, pos + n); }

    std::string readStringToNull(size_t maxLen = 32767) {
        std::string s;
        while (pos < size && s.size() < maxLen) {
            uint8_t c = data[pos++];
            if (c == 0) break;
            s.push_back((char)c);
        }
        return s;
    }

    std::string readAlignedString() {
        int32_t len = readI32();
        if (len < 0 || len > (int32_t)remaining() || len > 1000000) {

            return "";
        }
        std::string s;
        if (len > 0) {
            s.assign((const char*)(data + pos), (size_t)len);
            pos += (size_t)len;
        }
        align(4);
        return s;
    }

    std::vector<uint8_t> readByteArray() {
        int32_t len = readI32();
        if (len < 0 || len > (int32_t)remaining()) return {};
        return readBytes((size_t)len);
    }

    std::vector<int32_t> readIntArray() {
        int32_t n = readI32();
        std::vector<int32_t> out;
        if (n < 0 || n > 1000000) return out;
        out.reserve((size_t)n);
        for (int32_t i = 0; i < n; ++i) out.push_back(readI32());
        return out;
    }
};

}
