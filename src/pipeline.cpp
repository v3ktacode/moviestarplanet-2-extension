#include "pipeline.h"

#include <algorithm>

#include <emscripten/val.h>

#include "salt_extraction.h"
#include "unity_containers.h"

using emscripten::val;

namespace apex {

std::string extractUGCSalt(const std::vector<uint8_t>& msp2Data) {
    std::vector<uint8_t> unity3d;
    if (isUnityWebData(msp2Data)) {
        unity3d = extractUnityWebData(msp2Data);
        if (unity3d.empty()) return "";
    } else if (isUnityFS(msp2Data)) {
        unity3d = msp2Data;
    } else {
        unity3d = msp2Data;
    }
    auto cabs = extractUnityFS(unity3d);
    std::vector<uint8_t>().swap(unity3d);

    std::stable_partition(cabs.begin(), cabs.end(),
        [](const std::pair<std::string, std::vector<uint8_t>>& c) {
            std::string n = c.first;
            for (auto& ch : n) { if (ch >= 'A' && ch <= 'Z') ch = (char)(ch - 'A' + 'a'); }
            return n.find("resources.assets") != std::string::npos;
        });
    std::string weakSalt, weakSource, weakCab;
    for (auto& cab : cabs) {
        std::string salt = extractFromSerializedFile(cab.second);
        if (!salt.empty()) {
            bool strong = g_saltSource.find("base64") != std::string::npos ||
                        g_saltSource.rfind("TypeTree PROD", 0) == 0;
            if (strong) return salt;
            if (weakSalt.empty()) { weakSalt = salt; weakSource = g_saltSource; weakCab = cab.first; }
        }

        std::vector<uint8_t>().swap(cab.second);
    }
    if (!weakSalt.empty()) {
        g_saltSource = weakSource;
        return weakSalt;
    }
    return "";
}

static void publishSalt(const std::string& salt) {
    val::global("window").set("_ugcSalt", salt);
}

void processBytes(std::vector<uint8_t>&& bytes, const std::string& url) {
    (void)url;
    if (bytes.empty()) return;
    std::string salt = extractUGCSalt(bytes);
    std::vector<uint8_t>().swap(bytes);
    if (!salt.empty()) publishSalt(salt);
}

}
