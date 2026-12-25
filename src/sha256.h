#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace apex {

std::string sha256Hex(const std::string& input);
std::vector<uint8_t> sha256Digest(const uint8_t* data, size_t len);
std::vector<uint8_t> hmacSha256(const std::vector<uint8_t>& key, const uint8_t* data, size_t len);

}
