#include "salt_extraction.h"

#include <memory>
#include <utility>

#include "binary_reader.h"
#include "serialized_file.h"
#include "type_tree.h"

namespace apex {

struct SaltCapture {
    std::string prod;
    std::string fallback;
    std::vector<std::pair<std::string, std::string>> all;
};

std::string g_saltSource;

static void readValue(std::shared_ptr<TypeTreeNode> node, Reader& r,
                      SaltCapture& cap, const std::string& envKey, std::string* strOut = nullptr, bool inEnv = false);

static void readValueArray(std::shared_ptr<TypeTreeNode> subtype, Reader& r, int32_t size,
                           SaltCapture& cap, const std::string& envKey, bool inEnv) {
    const std::string& t = subtype->type;
    bool align = (subtype->metaFlag & 0x4000) != 0;
    if (t=="SInt8"||t=="UInt8"||t=="char") {
        for (int32_t i=0;i<size;++i) (void)r.readU8();
    } else if (t=="bool") {
        for (int32_t i=0;i<size;++i) (void)r.readBool();
    } else if (t=="short"||t=="SInt16"||t=="unsigned short"||t=="UInt16") {
        for (int32_t i=0;i<size;++i) (void)r.readU16();
    } else if (t=="int"||t=="SInt32"||t=="unsigned int"||t=="UInt32"||t=="Type*") {
        for (int32_t i=0;i<size;++i) (void)r.readU32();
    } else if (t=="long long"||t=="SInt64"||t=="unsigned long long"||t=="UInt64"||t=="FileSize") {
        for (int32_t i=0;i<size;++i) (void)r.readU64();
    } else if (t=="float") {
        for (int32_t i=0;i<size;++i) (void)r.readFloat();
    } else if (t=="double") {
        for (int32_t i=0;i<size;++i) (void)r.readDouble();
    } else if (t=="string") {
        for (int32_t i=0;i<size;++i) {
            std::string s = r.readAlignedString();
            if (subtype->name=="UGCSalt" && inEnv) {
                cap.all.push_back({envKey, s});
                if (envKey=="BUILD_PRODUCTION") {
                    cap.prod = s;
                } else if (cap.fallback.empty()) {
                    cap.fallback = s;
                }
            }
        }
        return;
    } else if (t=="TypelessData") {
        for (int32_t i=0;i<size;++i) (void)r.readByteArray();
        return;
    } else if (t=="pair") {
        for (int32_t i=0;i<size;++i) readValue(subtype, r, cap, envKey, nullptr, inEnv);
        return;
    } else if (!subtype->children.empty() && subtype->children[0]->type=="Array") {
        for (int32_t i=0;i<size;++i) readValue(subtype, r, cap, envKey, nullptr, inEnv);
        return;
    } else {
        for (int32_t i=0;i<size;++i) readValue(subtype, r, cap, envKey, nullptr, inEnv);
        return;
    }
    if (align) r.align(4);
}

static void readValue(std::shared_ptr<TypeTreeNode> node, Reader& r,
                      SaltCapture& cap, const std::string& envKey, std::string* strOut, bool inEnv) {
    if (!node) return;
    bool align = (node->metaFlag & 0x4000) != 0;
    const std::string& t = node->type;

    if (t=="SInt8"||t=="UInt8"||t=="char") { (void)r.readU8(); }
    else if (t=="bool") { (void)r.readBool(); }
    else if (t=="short"||t=="SInt16"||t=="unsigned short"||t=="UInt16") { (void)r.readU16(); }
    else if (t=="int"||t=="SInt32"||t=="unsigned int"||t=="UInt32"||t=="Type*") { (void)r.readU32(); }
    else if (t=="long long"||t=="SInt64"||t=="unsigned long long"||t=="UInt64"||t=="FileSize") { (void)r.readU64(); }
    else if (t=="float") { (void)r.readFloat(); }
    else if (t=="double") { (void)r.readDouble(); }
    else if (t=="string") {
        std::string s = r.readAlignedString();
        if (strOut) *strOut = s;
        if (node->name=="UGCSalt" && inEnv) {
            cap.all.push_back({envKey, s});
            if (envKey=="BUILD_PRODUCTION") {
                cap.prod = s;
            } else {
                if (cap.fallback.empty()) {
                    cap.fallback = s;
                }
            }
        }
    }
    else if (t=="TypelessData") { (void)r.readByteArray(); }
    else if (t=="pair") {
        if (node->children.size() >= 2) {
            auto keyNode = node->children[0];
            auto valNode = node->children[1];
            if (keyNode->type=="string") {
                std::string keyStr = r.readAlignedString();

                if (keyNode->metaFlag & 0x4000) r.align(4);
                std::string newEnv = keyStr;
                readValue(valNode, r, cap, newEnv, nullptr, inEnv);
            } else {
                readValue(keyNode, r, cap, envKey, nullptr, inEnv);
                readValue(valNode, r, cap, envKey, nullptr, inEnv);
            }
        }
    }
    else if (!node->children.empty() && node->children[0]->type=="Array") {
        if (node->children[0]->metaFlag & 0x4000) align = true;
        int32_t sz = r.readI32();
        if (sz < 0 || sz > 1000000) {
            return;
        }
        if (node->children[0]->children.size() >= 2) {
            auto subtype = node->children[0]->children[1];
            if (subtype->metaFlag & 0x4000) {
                readValueArray(subtype, r, sz, cap, envKey, inEnv);
            } else {
                for (int32_t i=0;i<sz;++i) readValue(subtype, r, cap, envKey, nullptr, inEnv);
            }
        }
    }
    else {

        std::string curEnv = envKey;
        for (auto& child : node->children) {
            std::string childEnv = curEnv;

            if (child->name=="BUILD_PRODUCTION" || child->name.rfind("BUILD_",0)==0) {
                childEnv = child->name;
                curEnv = child->name;
            }

            bool childInEnv = inEnv || (child->name=="environmentElements");
            std::string childStr;
            readValue(child, r, cap, childEnv, &childStr, childInEnv);

            if (child->type=="string" && childStr.size() > 6 && childStr.rfind("BUILD_",0)==0) {
                curEnv = childStr;
            }
        }
    }
    if (align) r.align(4);
}

static bool isPrintableAscii(const std::string& s) {
    if (s.empty() || s.size() > 200) return false;
    for (unsigned char c : s) {
        if (c < 32 || c > 126) return false;
    }
    return true;
}

static std::string extractFallback(const std::vector<uint8_t>& bytes,
                                   const SerializedFileInfo& sf) {

    std::string strongAligned, strongAlignedSource;
    std::string rawAfterProd, rawAfterProdSource;
    std::string rawAnywhere, rawAnywhereSource;
    std::string weakSalt, weakSource;
    for (auto& obj : sf.objects) {
        if (obj.classId != 114) continue;
        if (obj.byteStart < 0 || obj.byteStart + obj.byteSize > (int64_t)bytes.size()) continue;
        Reader r(bytes.data() + (size_t)obj.byteStart, (size_t)obj.byteSize, sf.littleEndian);

        struct StrRec { size_t off; std::string s; };
        std::vector<StrRec> strs;

        for (size_t scanPos = 0; scanPos + 4 <= r.size; scanPos += 4) {
            Reader tmp = r;
            tmp.pos = scanPos;
            int32_t len = tmp.readI32();
            if (len >= 1 && len <= 200 && scanPos + 4 + (size_t)len <= r.size) {
                std::string s((const char*)(r.data + scanPos + 4), (size_t)len);
                if (isPrintableAscii(s)) {

                    size_t after = scanPos + 4 + (size_t)len;
                    size_t aligned = (after + 3) & ~(size_t)3;

                    bool padOk = true;
                    for (size_t p = after; p < aligned && p < r.size; ++p) {
                        if (r.data[p] != 0) { padOk = false; break; }
                    }
                    if (padOk) strs.push_back({scanPos, s});
                }
            }
        }
        bool isGameConfig = false;
        for (auto& sr : strs) if (sr.s=="GameConfig") { isGameConfig = true; break; }
        if (!isGameConfig) continue;
        long long prodKeyOff = -1;
        for (auto& sr : strs) if (sr.s=="BUILD_PRODUCTION") { prodKeyOff = (long long)sr.off; break; }
        auto looksLikeUrl = [](const std::string& s) { return s.find("://") != std::string::npos; };

        auto looksLikeBase64 = [](const std::string& s) {
            if (s.size() < 16 || (s.size() % 4) != 0) return false;
            size_t pad = 0;
            for (size_t k = s.size(); k > 0 && s[k - 1] == '='; --k) ++pad;
            if (pad > 2) return false;
            for (size_t k = 0; k + pad < s.size(); ++k) {
                char c = s[k];
                bool ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                          (c >= '0' && c <= '9') || c == '+' || c == '/';
                if (!ok) return false;
            }
            return true;
        };

        for (size_t i=0;i<strs.size();++i) {
            if (strs[i].s!="BUILD_PRODUCTION") continue;
            size_t j = i+1;
            int rang = 0;
            while (j < strs.size() && strs[j].s.rfind("BUILD_",0) != 0) {
                const std::string& cand = strs[j].s;
                if (looksLikeBase64(cand)) {
                    if (strongAligned.empty()) {
                        strongAligned = cand;
                        strongAlignedSource = "fallback PROD rang=" + std::to_string(rang) + " @" + std::to_string(strs[j].off) + " (base64) pathId=" + std::to_string(obj.pathId);
                    }
                } else if (weakSalt.empty() && cand.size() >= 8 && !looksLikeUrl(cand)) {
                    weakSalt = cand;
                    weakSource = "fallback PROD rang=" + std::to_string(rang) + " @" + std::to_string(strs[j].off) + " pathId=" + std::to_string(obj.pathId);
                }
                rang++;
                ++j;
            }
        }

        {
            auto isB64 = [](unsigned char c) {
                return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                       (c >= '0' && c <= '9') || c == '+' || c == '/';
            };
            for (size_t p = 0; p < r.size; ) {
                unsigned char c = r.data[p];
                if (!isB64(c)) { ++p; continue; }
                size_t start = p;
                bool hasPlusSlash = false;
                while (p < r.size && isB64(r.data[p])) {
                    if (r.data[p] == '+' || r.data[p] == '/') hasPlusSlash = true;
                    ++p;
                }
                size_t coreEnd = p;
                size_t pad = 0;
                while (p < r.size && r.data[p] == '=' && pad < 2) { ++pad; ++p; }
                size_t total = (coreEnd - start) + pad;
                if (total >= 24 && (total % 4) == 0 && (pad > 0 || hasPlusSlash)) {
                    std::string cand((const char*)(r.data + start), total);
                    std::string src = "fallback brut base64 @" + std::to_string(start) + " pathId=" + std::to_string(obj.pathId);
                    if (rawAnywhere.empty()) { rawAnywhere = cand; rawAnywhereSource = src; }
                    if (prodKeyOff >= 0 && (long long)start > prodKeyOff && rawAfterProd.empty()) {
                        rawAfterProd = cand; rawAfterProdSource = src;
                    }
                }
            }
        }

    }
    if (!strongAligned.empty()) {
        g_saltSource = strongAlignedSource;
        return strongAligned;
    }
    if (!rawAfterProd.empty()) {
        g_saltSource = rawAfterProdSource;
        return rawAfterProd;
    }
    if (!rawAnywhere.empty()) {
        g_saltSource = rawAnywhereSource;
        return rawAnywhere;
    }
    if (!weakSalt.empty()) {
        g_saltSource = weakSource;
        return weakSalt;
    }
    return "";
}

std::string extractFromSerializedFile(const std::vector<uint8_t>& bytes) {
    SerializedFileInfo sf;
    if (!parseSerializedFile(bytes, sf)) {
        return "";
    }

    if (sf.enableTypeTree) {
        for (int pass = 0; pass < 2; ++pass) {
            for (auto& obj : sf.objects) {
                if (obj.classId != 114) continue;
                if (obj.typeIndex < 0 || obj.typeIndex >= (int)sf.types.size()) continue;
                auto node = sf.types[(size_t)obj.typeIndex].node;
                if (!node) continue;
                bool isGameConfigType = (node->name == "GameConfig") || (node->type == "GameConfig");
                if (pass == 0 && !isGameConfigType) continue;
                if (pass == 1 && isGameConfigType) continue;
                if (obj.byteStart < 0 || obj.byteStart + obj.byteSize > (int64_t)bytes.size()) continue;
                Reader r(bytes.data() + (size_t)obj.byteStart, (size_t)obj.byteSize, sf.littleEndian);
                SaltCapture cap;
                readValue(node, r, cap, "");
                if (!cap.prod.empty()) {
                    g_saltSource = "TypeTree PROD pathId=" + std::to_string(obj.pathId) + " type=" + node->name;
                    return cap.prod;
                }
            }
        }
    }

    std::string fb = extractFallback(bytes, sf);
    return fb;
}

}
