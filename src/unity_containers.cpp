#include "unity_containers.h"

#include "binary_reader.h"
#include "lz4.h"

namespace apex {

bool isUnityWebData(const std::vector<uint8_t>& d) {
    if (d.size() < 20) return false;
    const char* sig = "UnityWebData1.0";
    return std::memcmp(d.data(), sig, 15) == 0;
}
bool isUnityFS(const std::vector<uint8_t>& d) {
    if (d.size() < 7) return false;
    return std::memcmp(d.data(), "UnityFS", 7) == 0;
}

std::vector<uint8_t> extractUnityWebData(const std::vector<uint8_t>& d) {
    if (!isUnityWebData(d)) return {};
    Reader r(d.data(), d.size(), true);
    r.skipBytes(16);
    uint32_t fileStartPos = r.readU32();
    struct Entry { uint32_t off; uint32_t sz; std::string name; };
    std::vector<Entry> entries;
    while (r.pos < fileStartPos && r.pos + 12 <= d.size()) {
        uint32_t off = r.readU32();
        uint32_t sz = r.readU32();
        uint32_t nameLen = r.readU32();
        if (nameLen > 1000 || r.pos + nameLen > d.size()) break;
        std::string name((const char*)(d.data() + r.pos), nameLen);
        r.skipBytes(nameLen);
        entries.push_back({off, sz, name});
    }

    for (auto& e : entries) {
        if (e.name.find("data.unity3d") != std::string::npos || e.name.find(".unity3d") != std::string::npos) {
            if ((size_t)e.off + e.sz <= d.size()) {
                return std::vector<uint8_t>(d.begin() + e.off, d.begin() + e.off + e.sz);
            }
        }
    }

    for (auto& e : entries) {
        if ((size_t)e.off + e.sz <= d.size() && e.sz >= 7) {
            if (std::memcmp(d.data() + e.off, "UnityFS", 7) == 0) {
                return std::vector<uint8_t>(d.begin() + e.off, d.begin() + e.off + e.sz);
            }
        }
    }
    return {};
}

struct UnityFSBlock { uint32_t uncomp; uint32_t comp; uint16_t flags; uint64_t offset; bool hasOffset; };
struct UnityFSNode { int64_t off; int64_t sz; uint32_t flags; std::string path; };

std::vector<std::pair<std::string, std::vector<uint8_t>>> extractUnityFS(const std::vector<uint8_t>& d) {
    std::vector<std::pair<std::string, std::vector<uint8_t>>> out;
    if (!isUnityFS(d)) {
        return out;
    }
    Reader r(d.data(), d.size(), false);
    std::string sig = r.readStringToNull();
    uint32_t fmtVer = r.readU32();
    std::string verPlayer = r.readStringToNull();
    std::string verEngine = r.readStringToNull();
    (void)r.readU64();
    uint32_t compSize = r.readU32();
    uint32_t uncompSize = r.readU32();
    uint32_t dataflags = r.readU32();
    if (sig != "UnityFS") { (void)r.readU8(); }

    int vmaj=0, vmin=0, vpatch=0;
    {
        int parts[3]={0,0,0}; int pi=0; int cur=0; bool inNum=false;
        for (char c : verEngine) {
            if (c>='0'&&c<='9') { cur=cur*10+(c-'0'); inNum=true; }
            else if (inNum) { if (pi<3) parts[pi++]=cur; cur=0; inNum=false; if (pi>=3) break; }
        }
        if (inNum && pi<3) parts[pi++]=cur;
        vmaj=parts[0]; vmin=parts[1]; vpatch=parts[2];
    }
    bool needAlign16 = (fmtVer >= 7) || (vmaj==2019 && (vmin>4 || (vmin==4 && vpatch>=15)));
    if (needAlign16) r.align(16);

    size_t start = r.pos;
    std::vector<uint8_t> blocksInfoBytes;
    bool atEnd = (dataflags & 0x80) != 0;
    if (atEnd) {
        if ((size_t)compSize > d.size()) { ; return out; }
        size_t endPos = d.size() - compSize;
        blocksInfoBytes.assign(d.begin()+endPos, d.begin()+endPos+compSize);
        r.seek(start);
    } else {
        if (r.pos + compSize > d.size()) { ; return out; }
        blocksInfoBytes = r.readBytes(compSize);
    }

    uint32_t compType = dataflags & 0x3F;
    std::vector<uint8_t> blocksInfo;
    if (compType==0) {
        blocksInfo = blocksInfoBytes;
    } else if (compType==2 || compType==3) {
        if (!decompressLZ4(blocksInfoBytes, uncompSize, blocksInfo)) {
            return out;
        }
    } else {
        return out;
    }
    std::vector<uint8_t>().swap(blocksInfoBytes);

    Reader br(blocksInfo.data(), blocksInfo.size(), false);
    br.skipBytes(16);
    int32_t blockCount = br.readI32();
    std::vector<UnityFSBlock> blocks;
    for (int32_t i=0;i<blockCount;++i) {
        UnityFSBlock b{};
        b.uncomp = br.readU32();
        b.comp = br.readU32();
        b.flags = br.readU16();
        b.hasOffset = (fmtVer >= 9);
        b.offset = b.hasOffset ? br.readU64() : 0;
        blocks.push_back(b);
    }
    int32_t nodeCount = br.readI32();
    std::vector<UnityFSNode> nodes;
    for (int32_t i=0;i<nodeCount;++i) {
        UnityFSNode n{};
        n.off = br.readI64();
        n.sz = br.readI64();
        n.flags = br.readU32();
        n.path = br.readStringToNull();
        nodes.push_back(n);
    }

    if (dataflags & 0x200) {
        r.align(16);
    }
    size_t baseOffset = r.pos;

    std::vector<uint8_t> all;
    size_t totalUncomp = 0;
    for (auto& b : blocks) totalUncomp += b.uncomp;
    all.reserve(totalUncomp);
    size_t curPos = baseOffset;
    for (auto& b : blocks) {
        size_t readPos = b.hasOffset ? (baseOffset + (size_t)b.offset) : curPos;
        if (readPos + b.comp > d.size()) { ; return out; }
        uint32_t bt = b.flags & 0x3F;
        if (bt==0) {
            all.insert(all.end(), d.begin()+readPos, d.begin()+readPos+b.comp);
        } else if (bt==2 || bt==3) {
            std::vector<uint8_t> comp(d.begin()+readPos, d.begin()+readPos+b.comp);
            std::vector<uint8_t> dec;
            if (!decompressLZ4(comp, b.uncomp, dec)) {
                return out;
            }
            all.insert(all.end(), dec.begin(), dec.end());
        } else {
            return out;
        }
        curPos = readPos + b.comp;

    }

    for (auto& n : nodes) {
        if (n.off < 0 || n.sz < 0 || (size_t)n.off + (size_t)n.sz > all.size()) continue;
        std::vector<uint8_t> fileBytes(all.begin()+n.off, all.begin()+n.off+n.sz);
        out.push_back({n.path, std::move(fileBytes)});
    }
    return out;
}

}
