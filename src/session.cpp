#include "session.h"

#include "json_utils.h"
#include "jwt.h"
#include "sha256.h"

using emscripten::val;

namespace apex {
namespace {

std::string g_profileId;
std::string g_waydId;
bool g_tokenDone = false;
std::string g_accessToken;
std::string g_apiBase = "https://eu.mspapis.com";
bool g_waydEditEnabled = true;
bool g_waydEditLoaded = false;

std::string lsGet(const std::string& key) {
    try {
        val r = val::global("localStorage").call<val>("getItem", key);
        if (r.isString()) return r.as<std::string>();
    } catch (...) {
    }
    return std::string();
}

void lsSet(const std::string& key, const std::string& value) {
    try {
        val::global("localStorage").call<void>("setItem", key, value);
    } catch (...) {
    }
}


std::string windowSalt() {
    try {
        val s = val::global("window")["_ugcSalt"];
        if (s.isString()) return s.as<std::string>();
    } catch (...) {
    }
    return std::string();
}

bool endsWith(const std::string& s, const std::string& suffix) {
    return s.size() >= suffix.size() &&
           s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
}

void setAccessTokenInternal(const std::string& token) {
    if (token.empty()) return;
    g_accessToken = token;
    if (g_profileId.empty()) {
        std::string pid = jwtFieldString(token, "profileId");
        if (!pid.empty()) {
            g_profileId = pid;
            lsSet("ugcProfileId", pid);
        }
    }
    std::string iss = jwtFieldString(token, "iss");
    if (iss.find("us.mspapis.com") != std::string::npos) g_apiBase = "https://us.mspapis.com";
    else if (iss.find("eu.mspapis.com") != std::string::npos) g_apiBase = "https://eu.mspapis.com";
}

void saveWaydIfMine(const std::string& type, const std::string& owner, const std::string& id) {
    if (type != "WAYD" || id.empty()) {
        return;
    }
    std::string profileId = sessionProfileId();
    if (profileId.empty()) {
        return;
    }
    if (owner != profileId) {
        return;
    }
    g_waydId = id;
    lsSet("waydId", id);
    try {
        val::global("window").set("_waydId", id);
    } catch (...) {
    }
}

}


bool isTokenEndpoint(const std::string& url) {
    return url.find("/loginidentity/connect/token") != std::string::npos;
}

bool isGraphqlEndpoint(const std::string& url) {
    return url.find("/edgeugc/graphql") != std::string::npos;
}

bool isContentEndpoint(const std::string& url) {
    if (url.find("/profilegeneratedcontent/v2/profiles/") == std::string::npos) return false;
    std::string base = url.substr(0, url.find('?'));
    while (!base.empty() && base.back() == '/') base.pop_back();
    return endsWith(base, "/games/j68d/content");
}

bool waydEditEnabled() {
    if (!g_waydEditLoaded) {
        g_waydEditLoaded = true;
        std::string v = lsGet("ugcWaydEditEnabled");
        if (v == "0") g_waydEditEnabled = false;
        else if (v == "1") g_waydEditEnabled = true;
    }
    return g_waydEditEnabled;
}

void setWaydEditEnabled(bool on) {
    g_waydEditEnabled = on;
    g_waydEditLoaded = true;
    lsSet("ugcWaydEditEnabled", on ? "1" : "0");
}

std::string sessionProfileId() {
    if (g_profileId.empty()) g_profileId = lsGet("ugcProfileId");
    return g_profileId;
}

std::string sessionWaydId() {
    if (g_waydId.empty()) g_waydId = lsGet("waydId");
    return g_waydId;
}

std::string sessionAccessToken() {
    return g_accessToken;
}

std::string sessionApiBase() {
    return g_apiBase;
}

void sessionCaptureBearer(const std::string& authHeader) {
    if (authHeader.rfind("Bearer ", 0) == 0) setAccessTokenInternal(authHeader.substr(7));
}

void sessionCaptureBase(const std::string& url) {
    if (url.find("us.mspapis.com") != std::string::npos) g_apiBase = "https://us.mspapis.com";
    else if (url.find("eu.mspapis.com") != std::string::npos) g_apiBase = "https://eu.mspapis.com";
}

void handleTokenValue(const std::string& idToken) {
    if (idToken.empty() || g_tokenDone) return;
    g_tokenDone = true;
    std::string profileId = jwtFieldString(idToken, "profileId");
    if (!profileId.empty()) {
        g_profileId = profileId;
        lsSet("ugcProfileId", profileId);
    }
    std::string hash = sha256Hex(windowSalt() + ":" + idToken);
    lsSet("ugcTokenHash", hash);
    try {
        val::global("window").set("_ugcTokenHash", hash);
    } catch (...) {
    }
}

void handleTokenJson(const std::string& json) {
    std::string token;
    if (jsonStringField(json, "id_token", token)) handleTokenValue(token);
    std::string access;
    if (jsonStringField(json, "access_token", access)) setAccessTokenInternal(access);
}

void handleGraphqlJson(const std::string& json) {
    std::string type, owner, id;
    bool ok = jsonTopLevelField(json, "ugc", "type", type) &&
              jsonTopLevelField(json, "ugc", "owner", owner) &&
              jsonTopLevelField(json, "ugc", "id", id);
    if (!ok) {
        ok = jsonStringField(json, "type", type) &&
             jsonStringField(json, "owner", owner) &&
             jsonStringField(json, "id", id);
    }
    if (!ok) {
        return;
    }
    saveWaydIfMine(type, owner, id);
}

void handleGraphqlObject(val ugc) {
    try {
        if (ugc.isUndefined() || ugc.isNull()) return;
        val t = ugc["type"];
        val o = ugc["owner"];
        val i = ugc["id"];
        if (!t.isString() || !o.isString() || !i.isString()) return;
        saveWaydIfMine(t.as<std::string>(), o.as<std::string>(), i.as<std::string>());
    } catch (...) {
    }
}

void onResponseText(const std::string& text, const std::string& url) {
    sessionCaptureBase(url);
    if (isTokenEndpoint(url)) {
        handleTokenJson(text);
    } else if (isGraphqlEndpoint(url)) {
        handleGraphqlJson(text);
    }
}

}
