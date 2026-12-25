#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace apex {

bool bsonFirstText(const std::vector<uint8_t>& doc, std::string& out);
bool bsonReplaceFirstText(const std::vector<uint8_t>& doc, const std::string& text,
                          std::vector<uint8_t>& out);
std::vector<uint8_t> bsonBuildWayd(const std::vector<uint8_t>& inner, const std::string& privacy);

}
