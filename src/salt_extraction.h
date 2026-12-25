#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace apex {

extern std::string g_saltSource;

std::string extractFromSerializedFile(const std::vector<uint8_t>& bytes);

}
