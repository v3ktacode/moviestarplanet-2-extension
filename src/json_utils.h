#pragma once

#include <string>

namespace apex {

bool jsonStringField(const std::string& json, const std::string& field, std::string& out);
bool jsonTopLevelField(const std::string& json, const std::string& parent,
                       const std::string& field, std::string& out);

}
