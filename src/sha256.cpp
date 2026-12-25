#include "sha256.h"

#include <cstdint>
#include <cstring>
#include <vector>

namespace apex {
namespace {

constexpr uint32_t kK[64] = {
    0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
    0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
    0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
    0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
    0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
    0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
    0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
    0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u,
};

inline uint32_t rotr(uint32_t x, uint32_t n) { return (x >> n) | (x << (32 - n)); }

inline uint32_t readBe32(const uint8_t* p) {
    return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | uint32_t(p[3]);
}

void sha256Block(uint32_t state[8], const uint8_t block[64]) {
    uint32_t w[64];
    for (int i = 0; i < 16; ++i) w[i] = readBe32(block + i * 4);
    for (int i = 16; i < 64; ++i) {
        uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
        uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    uint32_t a = state[0], b = state[1], c = state[2], d = state[3];
    uint32_t e = state[4], f = state[5], g = state[6], h = state[7];
    for (int i = 0; i < 64; ++i) {
        uint32_t s1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
        uint32_t ch = (e & f) ^ (~e & g);
        uint32_t t1 = h + s1 + ch + kK[i] + w[i];
        uint32_t s0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
        uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
        uint32_t t2 = s0 + maj;
        h = g; g = f; f = e; e = d + t1;
        d = c; c = b; b = a; a = t1 + t2;
    }
    state[0] += a; state[1] += b; state[2] += c; state[3] += d;
    state[4] += e; state[5] += f; state[6] += g; state[7] += h;
}

}

std::vector<uint8_t> sha256Digest(const uint8_t* data, size_t len) {
    uint32_t state[8] = {0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
                         0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u};
    std::vector<uint8_t> msg;
    if (len > 0 && data) msg.assign(data, data + len);
    uint64_t bitLen = uint64_t(msg.size()) * 8;
    msg.push_back(0x80);
    while ((msg.size() % 64) != 56) msg.push_back(0);
    for (int i = 7; i >= 0; --i) msg.push_back(uint8_t((bitLen >> (i * 8)) & 0xFF));
    for (size_t off = 0; off < msg.size(); off += 64) sha256Block(state, msg.data() + off);
    std::vector<uint8_t> out;
    out.reserve(32);
    for (int i = 0; i < 8; ++i) {
        out.push_back(uint8_t((state[i] >> 24) & 0xFF));
        out.push_back(uint8_t((state[i] >> 16) & 0xFF));
        out.push_back(uint8_t((state[i] >> 8) & 0xFF));
        out.push_back(uint8_t(state[i] & 0xFF));
    }
    return out;
}

std::string sha256Hex(const std::string& input) {
    std::vector<uint8_t> digest =
        sha256Digest(reinterpret_cast<const uint8_t*>(input.data()), input.size());
    static const char* hex = "0123456789abcdef";
    std::string out;
    out.reserve(64);
    for (uint8_t b : digest) {
        out.push_back(hex[(b >> 4) & 0xF]);
        out.push_back(hex[b & 0xF]);
    }
    return out;
}

std::vector<uint8_t> hmacSha256(const std::vector<uint8_t>& key, const uint8_t* data, size_t len) {
    const size_t blockSize = 64;
    std::vector<uint8_t> k = key;
    if (k.size() > blockSize) k = sha256Digest(k.data(), k.size());
    k.resize(blockSize, 0);
    std::vector<uint8_t> inner;
    inner.reserve(blockSize + len);
    for (size_t i = 0; i < blockSize; ++i) inner.push_back(uint8_t(k[i] ^ 0x36));
    if (len > 0 && data) inner.insert(inner.end(), data, data + len);
    std::vector<uint8_t> innerHash = sha256Digest(inner.data(), inner.size());
    std::vector<uint8_t> outer;
    outer.reserve(blockSize + innerHash.size());
    for (size_t i = 0; i < blockSize; ++i) outer.push_back(uint8_t(k[i] ^ 0x5C));
    outer.insert(outer.end(), innerHash.begin(), innerHash.end());
    return sha256Digest(outer.data(), outer.size());
}

}
