#pragma once

#include <string>
#include <utility>
#include <vector>

namespace apex {

struct JsonValue {
    enum class Type { Null, Bool, Number, String, Array, Object };

    Type type = Type::Null;
    bool boolValue = false;
    double numberValue = 0;
    std::string numberRaw;
    std::string stringValue;
    std::vector<JsonValue> arrayValue;
    std::vector<std::pair<std::string, JsonValue>> objectValue;

    const JsonValue* find(const std::string& key) const;
    JsonValue* findMutable(const std::string& key);
    void setField(const std::string& key, JsonValue value);
    std::string asString(const std::string& fallback = "") const;
    int asInt(int fallback = 0) const;
};

bool parseJson(const std::string& text, JsonValue& out);
bool stringifyJson(const JsonValue& value, std::string& out);

}
