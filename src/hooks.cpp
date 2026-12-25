#include "hooks.h"

#include <cctype>
#include <cstdint>
#include <string>
#include <vector>

#include "bson_check.h"
#include "js_bridge.h"
#include "session.h"

using emscripten::val;

namespace apex {

static val forward(val target, val thisArg, val args) {
    return val::global("Reflect").call<val>("apply", target, thisArg, args);
}

static bool isTargetURL(const std::string& url) {
    if (url.find("MSP2.data") != std::string::npos) return true;
    if (url.find("data.unity3d") != std::string::npos) return true;
    return false;
}

static int argsLength(val args) {
    try {
        return args["length"].as<int>();
    } catch (...) {
        return 0;
    }
}

static std::string getFetchURL(val args) {
    try {
        if (argsLength(args) < 1) return "";
        val a0 = args[0];
        if (a0.isUndefined() || a0.isNull()) return "";
        if (a0.isString()) return a0.as<std::string>();
        val u = a0["url"];
        if (!u.isUndefined() && !u.isNull() && u.isString()) return u.as<std::string>();
    } catch (...) {}
    return "";
}

static bool eqIgnoreCase(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (std::tolower((unsigned char)a[i]) != std::tolower((unsigned char)b[i])) return false;
    }
    return true;
}

static val copyArgsArray(val args) {
    val arr = val::array();
    int len = argsLength(args);
    for (int i = 0; i < len; ++i) arr.call<void>("push", args[i]);
    return arr;
}

static bool tryBodyBytes(val body, std::vector<uint8_t>& out) {
    try {
        if (body.isUndefined() || body.isNull() || body.isString()) return false;
        if (body["byteLength"].isUndefined()) return false;
        out = valToBytes(body);
        return !out.empty();
    } catch (...) {
        return false;
    }
}

static std::string fetchMethod(val args) {
    try {
        if (argsLength(args) > 1) {
            val init = args[1];
            if (!init.isUndefined() && !init.isNull() && !init.isString()) {
                val m = init["method"];
                if (m.isString()) return m.as<std::string>();
            }
        }
        if (argsLength(args) < 1) return "";
        val a0 = args[0];
        if (!a0.isUndefined() && !a0.isNull() && !a0.isString()) {
            val m = a0["method"];
            if (m.isString()) return m.as<std::string>();
        }
    } catch (...) {}
    return "";
}


static bool makeRewriteFetchArgs(val args, const std::string& url, val& newArgs) {
    if (!waydEditEnabled()) return false;
    try {
        if (!isContentEndpoint(url)) return false;
        std::string method = fetchMethod(args);
        if (!eqIgnoreCase(method, "POST")) {
            return false;
        }
        if (argsLength(args) < 2) {
            return false;
        }
        val init = args[1];
        if (init.isUndefined() || init.isNull() || init.isString()) {
            return false;
        }
        std::vector<uint8_t> bytes;
        if (!tryBodyBytes(init["body"], bytes)) {
            return false;
        }
        if (!isWaydBson(bytes)) {
            return false;
        }
        std::string waydId = sessionWaydId();
        if (waydId.empty()) {
            return false;
        }
        val newInit = val::global("Object").call<val>("assign", val::object(), init);
        newInit.set("method", std::string("PUT"));
        newArgs = val::array();
        newArgs.call<void>("push", val(url + "/" + waydId));
        newArgs.call<void>("push", newInit);
        return true;
    } catch (...) {
        return false;
    }
}

static void rewriteXhrIfNeeded(val xhr, val args) {
    if (!waydEditEnabled()) return;
    try {
        val info = xhr["_ugcOpenInfo"];
        if (info.isUndefined() || info.isNull()) return;
        val m = info["method"];
        std::string method = m.isString() ? m.as<std::string>() : std::string();
        if (!eqIgnoreCase(method, "POST")) {
            return;
        }
        if (argsLength(args) < 1) {
            return;
        }
        std::vector<uint8_t> bytes;
        if (!tryBodyBytes(args[0], bytes)) {
            return;
        }
        if (!isWaydBson(bytes)) {
            return;
        }
        std::string waydId = sessionWaydId();
        if (waydId.empty()) {
            return;
        }
        val u = info["url"];
        if (!u.isString()) return;
        std::string newUrl = u.as<std::string>() + "/" + waydId;
        val openArgs = info["openArgs"];
        val newOpenArgs = val::array();
        newOpenArgs.call<void>("push", val(std::string("PUT")));
        newOpenArgs.call<void>("push", val(newUrl));
        int olen = argsLength(openArgs);
        for (int i = 2; i < olen; ++i) newOpenArgs.call<void>("push", openArgs[i]);
        val rt = xhr["responseType"];
        std::string rtStr = rt.isString() ? rt.as<std::string>() : std::string();
        val origOpen = xhr["_ugcOrigOpen"];
        if (origOpen.isUndefined() || origOpen.isNull()) {
            return;
        }
        forward(origOpen, xhr, newOpenArgs);
        val hdrs = xhr["_ugcRequestHeaders"];
        val origHdr = xhr["_ugcOrigSetRequestHeader"];
        int hlen = argsLength(hdrs);
        if (!hdrs.isUndefined() && !hdrs.isNull() && !origHdr.isUndefined() && !origHdr.isNull()) {
            for (int i = 0; i < hlen; ++i) forward(origHdr, xhr, hdrs[i]);
        }
        if (!rtStr.empty()) {
            try { xhr.set("responseType", rtStr); } catch (...) {}
        }
        xhr.set("_ugcOpenInfo", val::undefined());
        xhr.set("_ugcRequestHeaders", val::array());
    } catch (...) {
    }
}

bool apexIsWaydBson(val buffer) {
    try {
        std::vector<uint8_t> bytes = valToBytes(buffer);
        return isWaydBson(bytes);
    } catch (...) {
        return false;
    }
}


static bool tryAsyncBlobRewrite(val target, val thisArg, val args, const std::string& url, val& promiseOut) {
    if (!waydEditEnabled()) return false;
    try {
        if (argsLength(args) < 1) return false;
        bool hasInit = argsLength(args) >= 2;
        val init = hasInit ? args[1] : val::undefined();
        bool initIsObj = hasInit && !init.isUndefined() && !init.isNull() && !init.isString();
        val body = initIsObj ? init["body"] : val::undefined();
        bool bodyBlob = false;
        bool arg0Req = false;
        try {
            bodyBlob = initIsObj && !body.isUndefined() && !body.isNull() && !body.isString() &&
                       !body["arrayBuffer"].isUndefined();
        } catch (...) {}
        try {
            val a0 = args[0];
            arg0Req = !a0.isUndefined() && !a0.isNull() && !a0.isString() &&
                      !a0["arrayBuffer"].isUndefined() && !a0["url"].isUndefined();
        } catch (...) {}
        if (!bodyBlob && !arg0Req) {
            return false;
        }
        std::string waydId = sessionWaydId();
        if (waydId.empty()) {
            return false;
        }
        val urlVal(url);
        val waydVal(waydId);
        apex_fetch_with_rewrite(target.as_handle(), thisArg.as_handle(), args.as_handle(),
                                   urlVal.as_handle(), waydVal.as_handle());
        promiseOut = val::global("window")["_ugcFetchPromise"];
        val::global("window").set("_ugcFetchPromise", val::undefined());
        if (promiseOut.isUndefined() || promiseOut.isNull()) return false;
        return true;
    } catch (...) {
        return false;
    }
}

static void captureAuthFromHeaders(val headers) {
    if (headers.isUndefined() || headers.isNull()) return;
    val getter = headers["get"];
    bool getterIsFn = false;
    try {
        getterIsFn = getter.typeOf().as<std::string>() == "function";
    } catch (...) {}
    if (getterIsFn) {
        try {
            val v = headers.call<val>("get", std::string("authorization"));
            if (v.isString()) sessionCaptureBearer(v.as<std::string>());
        } catch (...) {}
    }
    try {
        val v = headers["authorization"];
        if (v.isString()) sessionCaptureBearer(v.as<std::string>());
    } catch (...) {}
    try {
        val v = headers["Authorization"];
        if (v.isString()) sessionCaptureBearer(v.as<std::string>());
    } catch (...) {}
}

static void captureAuthFromFetch(val args) {
    try {
        if (argsLength(args) > 1) {
            val init = args[1];
            if (!init.isUndefined() && !init.isNull() && !init.isString()) captureAuthFromHeaders(init["headers"]);
        }
    } catch (...) {}
    try {
        if (argsLength(args) < 1) return;
        val a0 = args[0];
        if (!a0.isUndefined() && !a0.isNull() && !a0.isString()) captureAuthFromHeaders(a0["headers"]);
    } catch (...) {}
}

val onFetch(val target, val thisArg, val args) {
    std::string url = getFetchURL(args);
    captureAuthFromFetch(args);
    if (!url.empty() && isTargetURL(url)) {
        try { val::global("window").set("_lastTargetURL", url); } catch (...) {}
    }
    val newArgs;
    val promise;
    bool havePromise = false;
    if (makeRewriteFetchArgs(args, url, newArgs)) {
        promise = forward(target, thisArg, newArgs);
        havePromise = true;
    } else if (isContentEndpoint(url) && eqIgnoreCase(fetchMethod(args), "POST")) {
        havePromise = tryAsyncBlobRewrite(target, thisArg, args, url, promise);
    }
    if (!havePromise) promise = forward(target, thisArg, args);
    promise.call<val>("then", val::module_property("onFetchResponse"),
                      val::module_property("onFetchError"));
    return promise;
}

void onFetchResponse(val response) {
    std::string url;
    try { url = response["url"].as<std::string>(); } catch (...) {}
    try { val::global("window").set("_lastResponseURL", url); } catch (...) {}
    if (!url.empty() && isTargetURL(url)) {
        try { val::global("window").set("_lastTargetURL", url); } catch (...) {}
        bool bridgeOk = false;
        try {
            val urlVal(url);
            apex_handle_fetch_response(response.as_handle(), urlVal.as_handle());
            bridgeOk = true;
        } catch (...) {
        }
        if (!bridgeOk) {
            val cloned = response.call<val>("clone");
            val abPromise = cloned.call<val>("arrayBuffer");
            abPromise.call<val>("then", val::module_property("onArrayBuffer"),
                                val::module_property("onFetchError"));
        }
    } else if (!url.empty() && (isTokenEndpoint(url) || isGraphqlEndpoint(url))) {
        bool bridgeOk = false;
        try {
            val urlVal(url);
            apex_handle_text_response(response.as_handle(), urlVal.as_handle());
            bridgeOk = true;
        } catch (...) {
        }
        if (!bridgeOk) {
            val text = response.call<val>("clone").call<val>("text");
            text.call<val>("then", val::module_property("onBody"),
                           val::module_property("onFetchError"));
        }
    } else {
        val text = response.call<val>("clone").call<val>("text");
        text.call<val>("then", val::module_property("onBody"),
                       val::module_property("onFetchError"));
    }
}

void onArrayBuffer(val buffer) {
    std::string url = "";
    try {
        val w = val::global("window");
        val u = w["_lastTargetURL"];
        if (!u.isUndefined() && !u.isNull() && u.isString()) url = u.as<std::string>();
    } catch (...) {}
    processBuffer(buffer, url);
}

void onBody(val body) {
    try {
        if (body.isString()) {
            std::string url = "";
            try {
                val w = val::global("window");
                val u = w["_lastResponseURL"];
                if (u.isUndefined() || u.isNull() || !u.isString()) u = w["_lastTargetURL"];
                if (u.isString()) url = u.as<std::string>();
            } catch (...) {}
            onResponseText(body.as<std::string>(), url);
            return;
        }
        if (!body["byteLength"].isUndefined()) {
            std::string url = "";
            try {
                val u = val::global("window")["_lastTargetURL"];
                if (!u.isUndefined() && u.isString()) url = u.as<std::string>();
            } catch (...) {}
            processBuffer(body, url);
            return;
        }
    } catch (...) {}
}

void onFetchError(val) {
}

val onOpen(val target, val xhr, val args) {
    std::string url;
    try { url = args[1].as<std::string>(); } catch (...) {}
    val res = forward(target, xhr, args);
    if (!url.empty() && isTargetURL(url)) {
        try { xhr.set("responseType", std::string("arraybuffer")); } catch (...) {}
        try { val::global("window").set("_lastTargetURL", url); } catch (...) {}
    }
    if (!url.empty() && isContentEndpoint(url)) {
        try {
            val info = val::object();
            info.set("method", args[0]);
            info.set("url", args[1]);
            info.set("openArgs", copyArgsArray(args));
            xhr.set("_ugcOrigOpen", target);
            xhr.set("_ugcOpenInfo", info);
            xhr.set("_ugcRequestHeaders", val::array());
        } catch (...) {}
    }
    return res;
}

val onSetRequestHeader(val target, val thisArg, val args) {
    try {
        val nm = args[0];
        val vv = args[1];
        if (nm.isString() && vv.isString() && eqIgnoreCase(nm.as<std::string>(), "authorization"))
            sessionCaptureBearer(vv.as<std::string>());
    } catch (...) {}
    try {
        val info = thisArg["_ugcOpenInfo"];
        if (!info.isUndefined() && !info.isNull()) {
            val hdrs = thisArg["_ugcRequestHeaders"];
            if (hdrs.isUndefined() || hdrs.isNull()) {
                hdrs = val::array();
                thisArg.set("_ugcRequestHeaders", hdrs);
            }
            val pair = val::array();
            pair.call<void>("push", args[0]);
            pair.call<void>("push", args[1]);
            hdrs.call<void>("push", pair);
            thisArg.set("_ugcOrigSetRequestHeader", target);
        }
    } catch (...) {}
    return forward(target, thisArg, args);
}

void onLoadEnd(val event) {
    val xhr = event["target"];
    std::string url;
    try { url = xhr["responseURL"].as<std::string>(); } catch (...) {}
    if (!url.empty() && isTargetURL(url)) {
        val resp = xhr["response"];
        processBuffer(resp, url);
        return;
    }
    if (!url.empty() && isTokenEndpoint(url)) {
        sessionCaptureBase(url);
        try {
            val resp = xhr["response"];
            if (resp.isString()) {
                handleTokenJson(resp.as<std::string>());
            } else if (!resp["byteLength"].isUndefined()) {
                std::vector<uint8_t> bytes = valToBytes(resp);
                handleTokenJson(std::string(bytes.begin(), bytes.end()));
            } else {
                val t = resp["id_token"];
                if (t.isString()) handleTokenValue(t.as<std::string>());
            }
        } catch (...) {}
        return;
    }
    if (!url.empty() && isGraphqlEndpoint(url)) {
        sessionCaptureBase(url);
        try {
            val resp = xhr["response"];
            if (resp.isString()) {
                handleGraphqlJson(resp.as<std::string>());
            } else if (!resp["byteLength"].isUndefined()) {
                std::vector<uint8_t> bytes = valToBytes(resp);
                handleGraphqlJson(std::string(bytes.begin(), bytes.end()));
            } else {
                handleGraphqlObject(resp["data"]["ugc"]);
            }
        } catch (...) {}
        return;
    }
}

val onSend(val target, val xhr, val args) {
    rewriteXhrIfNeeded(xhr, args);
    val options = val::object();
    options.set("once", true);
    xhr.call<void>("addEventListener", std::string("loadend"),
                   val::module_property("onLoadEnd"), options);
    return forward(target, xhr, args);
}

}
