#pragma once

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace apex {

bool isUnityWebData(const std::vector<uint8_t>& d);
bool isUnityFS(const std::vector<uint8_t>& d);

std::vector<uint8_t> extractUnityWebData(const std::vector<uint8_t>& d);

std::vector<std::pair<std::string, std::vector<uint8_t>>> extractUnityFS(const std::vector<uint8_t>& d);

}
