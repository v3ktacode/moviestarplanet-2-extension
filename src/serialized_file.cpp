#include "serialized_file.h"

namespace apex {

bool parseSerializedFile(const std::vector<uint8_t>& bytes, SerializedFileInfo& out) {
    if (bytes.size() < 16) return false;
    Reader r(bytes.data(), bytes.size(), false);
    uint32_t metadataSize = r.readU32();
    uint32_t fileSize = r.readU32();
    int32_t version = r.readI32();
    uint32_t dataOffset32 = r.readU32();
    out.version = version;
    out.dataOffset = dataOffset32;
    (void)metadataSize; (void)fileSize;

    bool little = true;
    if (version >= 9) {
        uint8_t endianByte = r.readU8();
        r.skipBytes(3);
        little = (endianByte == 0);
        if (version >= 22) {
            metadataSize = r.readU32();
            uint64_t fs = r.readU64();
            uint64_t doff = r.readU64();
            (void)r.readU64();
            (void)fs;
            out.dataOffset = (int64_t)doff;
        }
    } else {

        if (fileSize > metadataSize && fileSize <= bytes.size()) {
            r.seek(fileSize - metadataSize);
        }
        uint8_t endianByte = r.readU8();
        little = (endianByte == 0);
    }
    r.littleEndian = little;
    out.littleEndian = little;

    if (version >= 7) {
        out.unityVersion = r.readStringToNull();
    }
    if (version >= 8) {
        (void)r.readI32();
    }
    if (version >= 13) {
        out.enableTypeTree = r.readBool();
    }

    int32_t typeCount = r.readI32();
    if (typeCount < 0 || typeCount > 10000) {
        return false;
    }
    out.types.reserve((size_t)typeCount);
    for (int32_t i = 0; i < typeCount; ++i) {
        SerializedType t;
        t.classId = r.readI32();
        if (version >= 16) { (void)r.readBool(); }
        if (version >= 17) { t.scriptTypeIndex = r.readI16(); }
        if (version >= 13) {

            bool needScriptId = (version < 16 && t.classId < 0) || (version >= 16 && t.classId == 114);
            if (needScriptId) { r.skipBytes(16); }
            r.skipBytes(16);
        }
        if (out.enableTypeTree) {
            if (version >= 23) {

                r.skipBytes(16);
                uint32_t sz = r.readU32();
                if (sz >= 8) {

                    std::vector<uint8_t> magic = r.readBytes(4);
                    int32_t blobVer = r.readI32();
                    (void)magic;
                    if (blobVer >= 12 || blobVer == 10) t.node = parseBlob(r, blobVer);
                    else t.node = parseOld(r, blobVer);
                    uint32_t refCount = r.readU32();
                    r.skipBytes((size_t)refCount * 16);
                }
            } else if (version >= 12 || version == 10) {
                t.node = parseBlob(r, version);
            } else {
                t.node = parseOld(r, version);
            }
            if (version >= 21) {
                t.typeDeps = r.readIntArray();
            }
        }
        out.types.push_back(std::move(t));
    }

    int32_t bigIdEnabled = 0;
    if (version >= 7 && version < 14) {
        bigIdEnabled = r.readI32();
    }

    int32_t objCount = r.readI32();
    if (objCount < 0 || objCount > 100000) {
        return false;
    }
    out.objects.reserve((size_t)objCount);
    for (int32_t i = 0; i < objCount; ++i) {
        ObjectInfo o;
        if (bigIdEnabled) o.pathId = r.readI64();
        else if (version < 14) o.pathId = r.readI32();
        else { r.align(4); o.pathId = r.readI64(); }

        int64_t byteStart;
        if (version >= 22) byteStart = r.readI64();
        else byteStart = r.readU32();
        byteStart += out.dataOffset;
        o.byteStart = byteStart;
        o.byteSize = r.readU32();
        o.typeId = r.readI32();

        if (version < 16) {
            o.classId = r.readU16();
            o.typeIndex = -1;
            for (size_t ti = 0; ti < out.types.size(); ++ti) {
                if (out.types[ti].classId == o.typeId) { o.typeIndex = (int)ti; break; }
            }
        } else {
            if (o.typeId < 0 || o.typeId >= (int32_t)out.types.size()) {
                o.typeIndex = -1; o.classId = 0;
            } else {
                o.typeIndex = o.typeId;
                o.classId = out.types[(size_t)o.typeId].classId;
            }
        }
        if (version < 11) { (void)r.readU16(); }
        if (version >= 11 && version < 17) { (void)r.readI16(); }
        if (version == 15 || version == 16) { (void)r.readU8(); }
        out.objects.push_back(o);
    }
    return true;
}

}
