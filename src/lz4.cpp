#include "lz4.h"

#include <algorithm>
#include <cstring>

namespace apex {

static bool lz4_decompress(const uint8_t* src, size_t srcSize,
                           uint8_t* dst, size_t dstCapacity,
                           size_t* outSize) {
    size_t ip = 0;
    size_t op = 0;
    while (ip < srcSize) {
        uint8_t token = src[ip++];
        size_t litLen = (token >> 4) & 0x0F;
        if (litLen == 15) {
            uint8_t b;
            do {
                if (ip >= srcSize) return false;
                b = src[ip++];
                litLen += b;
            } while (b == 255);
        }
        if (op + litLen > dstCapacity) return false;
        if (ip + litLen > srcSize) return false;
        if (litLen > 0) {
            std::memcpy(dst + op, src + ip, litLen);
            ip += litLen;
            op += litLen;
        }
        if (ip >= srcSize) break;
        if (ip + 2 > srcSize) return false;
        size_t offset = (size_t)src[ip] | ((size_t)src[ip + 1] << 8);
        ip += 2;
        if (offset == 0 || offset > op) return false;
        size_t matchLen = token & 0x0F;
        if (matchLen == 15) {
            uint8_t b;
            do {
                if (ip >= srcSize) return false;
                b = src[ip++];
                matchLen += b;
            } while (b == 255);
        }
        matchLen += 4;
        if (op + matchLen > dstCapacity) return false;
        size_t matchPos = op - offset;

        for (size_t i = 0; i < matchLen; ++i) {
            dst[op++] = dst[matchPos++];
        }
    }
    if (outSize) *outSize = op;
    return true;
}

bool decompressLZ4(const std::vector<uint8_t>& comp, size_t uncompSize,
                          std::vector<uint8_t>& out) {
    out.assign(uncompSize, 0);
    if (uncompSize == 0) return true;
    size_t outSize = 0;
    bool ok = lz4_decompress(comp.data(), comp.size(), out.data(), uncompSize, &outSize);
    if (!ok) return false;
    out.resize(outSize);
    return true;
}

}
