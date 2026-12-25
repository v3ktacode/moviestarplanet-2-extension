#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "binary_reader.h"

namespace apex {

struct TypeTreeNode {
    std::string type;
    std::string name;
    int32_t byteSize = 0;
    int32_t index = 0;
    int32_t typeFlags = 0;
    int32_t version = 0;
    int32_t metaFlag = 0;
    uint64_t refTypeHash = 0;
    int level = 0;
    std::vector<std::shared_ptr<TypeTreeNode>> children;
};

std::shared_ptr<TypeTreeNode> parseBlob(Reader& r, int version);

std::shared_ptr<TypeTreeNode> parseOld(Reader& r, int version);

}
