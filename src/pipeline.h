#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace apex {

std::string extractUGCSalt(const std::vector<uint8_t>& msp2Data);

void processBytes(std::vector<uint8_t>&& bytes, const std::string& url);

}
