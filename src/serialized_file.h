#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "type_tree.h"

namespace apex {

struct SerializedType {
    int32_t classId = 0;
    int16_t scriptTypeIndex = -1;
    std::shared_ptr<TypeTreeNode> node;
    std::string className, nameSpace, assemblyName;
    std::vector<int32_t> typeDeps;
};

struct ObjectInfo {
    int64_t pathId = 0;
    int64_t byteStart = 0;
    uint32_t byteSize = 0;
    int32_t typeId = 0;
    int32_t classId = 0;
    int typeIndex = -1;
};

struct SerializedFileInfo {
    int version = 0;
    bool littleEndian = true;
    bool enableTypeTree = true;
    std::string unityVersion;
    std::vector<SerializedType> types;
    std::vector<ObjectInfo> objects;
    int64_t dataOffset = 0;
};

bool parseSerializedFile(const std::vector<uint8_t>& bytes, SerializedFileInfo& out);

}
