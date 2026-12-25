#include "js_bridge.h"

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "pipeline.h"

using emscripten::val;

EM_JS(void, apex_handle_fetch_response, (emscripten::EM_VAL responseVal, emscripten::EM_VAL urlVal), {
    var response = Emval.toValue(responseVal);
    var url = Emval.toValue(urlVal);
    var status = null;
    try { status = response.status; } catch (e) { status = null; }
    var attempts = 0;
    function handleBuffer(buf) {
        var name = '?';
        try { name = (buf && buf.constructor && buf.constructor.name) ? buf.constructor.name : '?'; } catch (e) { name = 'error'; }
        if (!buf || !buf.byteLength) {
            refetch();
            return;
        }
        if (window._ugcSaltDone) {
            return;
        }
        window._ugcSaltDone = true;
        var len = buf.byteLength;
        var ptr = Module.apex_alloc(len);
        if (!ptr) {
            Module.apex_process_ptr(0, 0, url);
            return;
        }
        var heap = null;
        if (typeof Module !== 'undefined' && Module.HEAPU8) { heap = Module.HEAPU8; }
        else if (typeof HEAPU8 !== 'undefined') { heap = HEAPU8; }
        if (!heap) {
            Module.apex_process_ptr(0, 0, url);
            return;
        }
        new Uint8Array(heap.buffer, ptr, len).set(new Uint8Array(buf));
        Module.apex_process_ptr(ptr, len, url);
    }
    function refetch() {
        if (window._ugcSaltDone) { return; }
        if (attempts >= 2) {
            Module.apex_process_ptr(0, 0, url);
            return;
        }
        attempts++;
        var u = url;
        if (attempts === 2) { u += (u.indexOf('?') === -1 ? '?' : '&') + '_apex_bust=1'; }
        fetch(u, {cache: 'reload', credentials: 'same-origin'}).then(function (r2) {
            if (r2.status === 304) { refetch(); return; }
            r2.arrayBuffer().then(function (buf2) {
                if (!buf2 || !buf2.byteLength) { refetch(); return; }
                handleBuffer(buf2);
            }, function (err2) {
                refetch();
            });
        }, function (err) {
            if (attempts >= 2) { Module.apex_process_ptr(0, 0, url); } else { refetch(); }
        });
    }
    if (status === 304) {
        refetch();
        return;
    }
    var cloned = null;
    try {
        cloned = response.clone();
    } catch (e) {
        refetch();
        return;
    }
    cloned.arrayBuffer().then(function (buf) {
        handleBuffer(buf);
    }, function (err) {
        refetch();
    });
});

EM_JS(void, apex_handle_text_response, (emscripten::EM_VAL responseVal, emscripten::EM_VAL urlVal), {
    var response = Emval.toValue(responseVal);
    var url = Emval.toValue(urlVal);
    try {
        response.clone().text().then(function(t) {
            Module.apex_on_response_text(t, url);
        }).catch(function() {});
    } catch (e) {}
});

EM_JS(void, apex_fetch_with_rewrite, (emscripten::EM_VAL target, emscripten::EM_VAL thisArg, emscripten::EM_VAL args, emscripten::EM_VAL url, emscripten::EM_VAL waydId), {
    var fn = Emval.toValue(target);
    var self = Emval.toValue(thisArg);
    var argList = Array.prototype.slice.call(Emval.toValue(args));
    var init = argList[1] || {};
    var body = init.body;
    var req = argList[0];
    var targetUrl = Emval.toValue(url);
    var wayd = Emval.toValue(waydId);
    function doFetch(list) { return Reflect.apply(fn, self, list); }
    function isWayd(buf) {
        try { return Module.apex_is_wayd_bson(buf); } catch (e) { return false; }
    }
    if (body && typeof body.arrayBuffer === 'function') {
        window._ugcFetchPromise = body.arrayBuffer().then(function(buf) {
            if (isWayd(buf)) {
                var newInit = Object.assign({}, init, { method: 'PUT' });
                return doFetch([targetUrl + '/' + wayd, newInit]);
            }
            return doFetch(argList);
        }, function() { return doFetch(argList); });
        return;
    }
    if (req && typeof req === 'object' && typeof req.arrayBuffer === 'function' && typeof req.url === 'string') {
        var src = req.clone ? req.clone() : req;
        window._ugcFetchPromise = src.arrayBuffer().then(function(buf) {
            if (isWayd(buf)) {
                var over = Object.assign({}, init, { method: 'PUT', body: buf });
                var withBody = new Request(req, over);
                var newReq = new Request(targetUrl + '/' + wayd, withBody);
                return doFetch([newReq]);
            }
            return doFetch(argList);
        }, function() { return doFetch(argList); });
        return;
    }
    window._ugcFetchPromise = doFetch(argList);
});

namespace apex {

static bool tryGetInt(val obj, const char* prop, long long& outVal) {
    try {
        val v = obj[prop];
        if (v.isUndefined() || v.isNull() || !v.isNumber()) return false;
        double d = v.as<double>();
        outVal = (long long)d;
        return true;
    } catch (...) {
        return false;
    }
}

static val makeU8From(val buf) {
    val args = val::array();
    args.call<void>("push", buf);
    return val::global("Reflect").call<val>("construct", val::global("Uint8Array"), args);
}

static val makeU8View(val buf, long long byteOffset, long long length) {
    val args = val::array();
    args.call<void>("push", buf);
    args.call<void>("push", (double)byteOffset);
    args.call<void>("push", (double)length);
    return val::global("Reflect").call<val>("construct", val::global("Uint8Array"), args);
}

std::vector<uint8_t> valToBytes(val buffer) {
    std::vector<uint8_t> out;
    if (buffer.isNull() || buffer.isUndefined()) {
        return out;
    }

    std::string typeStr = "?";
    try { typeStr = buffer.typeOf().as<std::string>(); } catch (...) {}
    std::string ctorName = "?";
    try {
        val c = buffer["constructor"];
        if (!c.isUndefined() && !c.isNull()) ctorName = c["name"].as<std::string>();
    } catch (...) {}
    bool isAB = false;
    try { isAB = buffer.instanceof(val::global("ArrayBuffer")); } catch (...) { isAB = false; }
    bool isView = false;
    try { isView = val::global("ArrayBuffer").call<bool>("isView", buffer); } catch (...) { isView = false; }
    long long byteLen = -1, lenProp = -1, byteOff = -1;
    bool hasByteLen = tryGetInt(buffer, "byteLength", byteLen);
    bool hasLen = tryGetInt(buffer, "length", lenProp);
    tryGetInt(buffer, "byteOffset", byteOff);

    val u8;
    try {
        if (isView) {

            val underlying = buffer["buffer"];
            long long off = 0, bl = 0;
            tryGetInt(buffer, "byteOffset", off);
            tryGetInt(buffer, "byteLength", bl);
            u8 = makeU8View(underlying, off, bl);
        } else if (isAB || hasByteLen) {
            u8 = makeU8From(buffer);
        } else if (hasLen) {
            u8 = makeU8From(buffer);
        } else {
            return out;
        }
    } catch (...) {
        return out;
    }

    long long len = -1;
    if (!tryGetInt(u8, "length", len)) tryGetInt(u8, "byteLength", len);
    if (len <= 0) {
        return out;
    }

    out.resize((size_t)len);

    val heapBuffer;
    std::string heapSrc;
    try {
        val heapU8 = val::global("HEAPU8");
        if (!heapU8.isUndefined() && !heapU8.isNull()) { heapBuffer = heapU8["buffer"]; heapSrc = "HEAPU8"; }
    } catch (...) {}
    if (heapSrc.empty()) {
        try {
            val wm = val::global("wasmMemory");
            if (!wm.isUndefined() && !wm.isNull()) { heapBuffer = wm["buffer"]; heapSrc = "wasmMemory"; }
        } catch (...) {}
    }
    if (heapSrc.empty()) {
        try {
            val mod = val::global("Module");
            if (!mod.isUndefined() && !mod.isNull()) {
                val h = mod["HEAPU8"];
                if (!h.isUndefined() && !h.isNull()) { heapBuffer = h["buffer"]; heapSrc = "Module.HEAPU8"; }
            }
        } catch (...) {}
    }
    if (heapSrc.empty()) {
        try {
            val h = val::module_property("HEAPU8");
            if (!h.isUndefined() && !h.isNull()) { heapBuffer = h["buffer"]; heapSrc = "module HEAPU8"; }
        } catch (...) {}
    }
    if (heapSrc.empty()) {
        try {
            val wm = val::module_property("wasmMemory");
            if (!wm.isUndefined() && !wm.isNull()) { heapBuffer = wm["buffer"]; heapSrc = "module wasmMemory"; }
        } catch (...) {}
    }
    long long heapLen = -1;
    bool heapOk = !heapSrc.empty() && tryGetInt(heapBuffer, "byteLength", heapLen) && heapLen >= len;

    bool copied = false;
    if (heapOk) {
        try {
            val dest = makeU8View(heapBuffer, (long long)(uintptr_t)out.data(), len);
            const long long CHUNK = 1 << 20;
            for (long long off = 0; off < len; off += CHUNK) {
                long long end = std::min(len, off + CHUNK);
                val sub = (off == 0 && end == len) ? u8
                                                   : u8.call<val>("subarray", (int)off, (int)end);
                dest.call<void>("set", sub, (int)off);
            }
            copied = true;
        } catch (...) {
            copied = false;
        }
    }
    if (!copied) {
        for (long long i = 0; i < len; ++i) {
            out[(size_t)i] = (uint8_t)u8[(int)i].as<int>();
        }
    }
    return out;
}

int apex_alloc(int len) {
    if (len <= 0) return 0;
    uint8_t* p = (uint8_t*)std::malloc((size_t)len);
    return p ? (int)(intptr_t)p : 0;
}

void apex_process_ptr(int ptr, int len, const std::string& url) {
    if (ptr == 0) return;
    if (len <= 0) {
        std::free((void*)(intptr_t)ptr);
        return;
    }
    const uint8_t* begin = (const uint8_t*)(intptr_t)ptr;
    std::vector<uint8_t> bytes(begin, begin + (size_t)len);
    std::free((void*)begin);
    processBytes(std::move(bytes), url);
}

void processBuffer(val buffer, const std::string& url) {
    std::vector<uint8_t> bytes = valToBytes(buffer);
    processBytes(std::move(bytes), url);
}

}
