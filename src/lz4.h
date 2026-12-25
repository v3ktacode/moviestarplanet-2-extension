#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace apex {

bool decompressLZ4(const std::vector<uint8_t>& comp, size_t uncompSize,
                   std::vector<uint8_t>& out);

}
