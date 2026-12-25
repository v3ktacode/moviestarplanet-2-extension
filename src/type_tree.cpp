#include "type_tree.h"

#include "common_strings.h"

namespace apex {

static std::string readBlobString(const std::vector<uint8_t>& strBuf, uint32_t value) {
    if ((value & 0x80000000u) == 0) {

        size_t off = (size_t)value;
        if (off >= strBuf.size()) return "";
        size_t end = off;
        while (end < strBuf.size() && strBuf[end] != 0) ++end;
        return std::string((const char*)(strBuf.data() + off), end - off);
    } else {
        uint32_t off = value & 0x7FFFFFFFu;
        return commonString(off);
    }
}

std::shared_ptr<TypeTreeNode> parseBlob(Reader& r, int version) {
    int32_t nodeCount = r.readI32();
    int32_t strBufSize = r.readI32();
    if (nodeCount < 0 || nodeCount > 100000 || strBufSize < 0 || strBufSize > (int32_t)r.remaining()) {
        return nullptr;
    }

    size_t nodeStructSize = 2 + 1 + 1 + 4 + 4 + 4 + 4 + 4;
    bool hasRefHash = (version >= 19);
    if (hasRefHash) nodeStructSize += 8;
    if ((size_t)nodeCount * nodeStructSize > r.remaining()) {
        return nullptr;
    }
    struct RawNode {
        int16_t ver; uint8_t level; uint8_t typeFlags;
        uint32_t typeOff; uint32_t nameOff;
        int32_t byteSize; int32_t index; int32_t metaFlag;
        uint64_t refHash;
    };
    std::vector<RawNode> raws;
    raws.reserve((size_t)nodeCount);
    for (int32_t i = 0; i < nodeCount; ++i) {
        RawNode n{};
        n.ver = r.readI16();
        n.level = r.readU8();
        n.typeFlags = r.readU8();
        n.typeOff = r.readU32();
        n.nameOff = r.readU32();
        n.byteSize = r.readI32();
        n.index = r.readI32();
        n.metaFlag = r.readI32();
        if (hasRefHash) n.refHash = r.readU64();
        raws.push_back(n);
    }
    std::vector<uint8_t> strBuf = r.readBytes((size_t)strBufSize);

    auto fakeRoot = std::make_shared<TypeTreeNode>();
    fakeRoot->level = -1;
    std::vector<std::shared_ptr<TypeTreeNode>> stack;
    stack.push_back(fakeRoot);
    std::shared_ptr<TypeTreeNode> parent = fakeRoot;
    std::shared_ptr<TypeTreeNode> prev = fakeRoot;

    for (auto& rn : raws) {
        auto node = std::make_shared<TypeTreeNode>();
        node->level = rn.level;
        node->type = readBlobString(strBuf, rn.typeOff);
        node->name = readBlobString(strBuf, rn.nameOff);
        node->byteSize = rn.byteSize;
        node->version = rn.ver;
        node->typeFlags = rn.typeFlags;
        node->index = rn.index;
        node->metaFlag = rn.metaFlag;
        node->refTypeHash = rn.refHash;

        if (node->level > prev->level) {
            stack.push_back(parent);
            parent = prev;
        } else if (node->level < prev->level) {
            while (!stack.empty() && node->level <= parent->level) {
                parent = stack.back(); stack.pop_back();
            }
        }
        parent->children.push_back(node);
        prev = node;
    }
    if (fakeRoot->children.empty()) return nullptr;
    return fakeRoot->children[0];
}

std::shared_ptr<TypeTreeNode> parseOld(Reader& r, int version) {

    auto dummyNode = std::make_shared<TypeTreeNode>();
    dummyNode->level = -1;
    auto dummyRoot = std::make_shared<TypeTreeNode>();
    dummyRoot->level = -1;
    dummyRoot->children.push_back(dummyNode);

    struct Frame { std::shared_ptr<TypeTreeNode> parent; int count; };
    std::vector<Frame> st;
    st.push_back({dummyRoot, 1});
    int guard = 0;
    while (!st.empty() && guard++ < 1000000) {
        Frame fr = st.back();
        if (fr.count == 1) st.pop_back();
        else st.back().count = fr.count - 1;

        std::string ntype = r.readStringToNull();
        std::string nname = r.readStringToNull();
        auto node = std::make_shared<TypeTreeNode>();
        node->level = fr.parent->level + 1;
        node->type = ntype;
        node->name = nname;
        node->byteSize = r.readI32();
        if (version == 2) { (void)r.readI32(); }
        if (version != 3) node->index = r.readI32();
        node->typeFlags = r.readI32();
        node->version = r.readI32();
        if (version != 3) node->metaFlag = r.readI32();

        fr.parent->children[fr.parent->children.size() - (size_t)fr.count] = node;
        int32_t childCount = r.readI32();
        if (childCount > 0) {
            node->children.assign((size_t)childCount, dummyNode);
            st.push_back({node, childCount});
        }
    }
    if (dummyRoot->children.empty()) return nullptr;
    return dummyRoot->children[0];
}

}
