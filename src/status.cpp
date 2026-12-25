#include "status.h"

#include <cstdint>
#include <string>
#include <vector>

#include <emscripten/val.h>

#include "bson_doc.h"
#include "js_bridge.h"
#include "json_value.h"
#include "menu.h"
#include "session.h"
#include "sha256.h"

using emscripten::val;

EM_JS(void, apex_status_http, (emscripten::EM_VAL method, emscripten::EM_VAL url, emscripten::EM_VAL body, emscripten::EM_VAL token), {
    var headers = {};
    headers['authorization'] = 'Bearer ' + Emval.toValue(token);
    var bodyVal = Emval.toValue(body);
    var hasBody = bodyVal !== undefined && bodyVal !== null;
    if (hasBody) headers['content-type'] = 'application/json';
    var opts = { method: Emval.toValue(method), headers: headers };
    if (hasBody) opts.body = bodyVal;
    fetch(Emval.toValue(url), opts).then(function(res) {
        return res.text().then(function(text) {
            Module.apex_on_status_http_done(res.status, text);
        }, function() {
            Module.apex_on_status_http_done(0, '');
        });
    }, function() {
        Module.apex_on_status_http_done(0, '');
    });
});

EM_JS(void, apex_status_get_bytes, (emscripten::EM_VAL url), {
    fetch(Emval.toValue(url)).then(function(res) {
        return res.arrayBuffer().then(function(buf) {
            Module.apex_on_status_bytes_done(res.status, buf);
        }, function() {
            Module.apex_on_status_bytes_done(0, new ArrayBuffer(0));
        });
    }, function() {
        Module.apex_on_status_bytes_done(0, new ArrayBuffer(0));
    });
});

EM_JS(void, apex_status_put_bson, (emscripten::EM_VAL url, emscripten::EM_VAL token, emscripten::EM_VAL signature, emscripten::EM_VAL bodyArr), {
    var headers = {};
    headers['authorization'] = 'Bearer ' + Emval.toValue(token);
    headers['content-type'] = 'application/bson';
    headers['signature'] = Emval.toValue(signature);
    var opts = { method: 'PUT', headers: headers, body: new Uint8Array(Emval.toValue(bodyArr)) };
    fetch(Emval.toValue(url), opts).then(function(res) {
        return res.text().then(function(text) {
            Module.apex_on_status_http_done(res.status, text);
        }, function() {
            Module.apex_on_status_http_done(0, '');
        });
    }, function() {
        Module.apex_on_status_http_done(0, '');
    });
});

namespace apex {
namespace {

enum class SStep {
    AttrDone,
    MetaDone,
    BytesDone,
    BsonPutDone,
    GqlDone,
    AttrPutDone,
};

enum class SMode {
    SetStatus,
    RestoreList,
    RestoreApply,
};

struct StatusRun {
    bool active = false;
    SMode mode = SMode::SetStatus;
    SStep pending = SStep::AttrDone;
    std::string token;
    std::string profileId;
    std::string base;
    std::string cdn;
    std::string newText;
    std::string waydId;
    std::string resourceId;
    std::string privacy = "Public";
    std::string restoreId;
    std::vector<StatusEntry> entries;
    std::vector<std::string> entryResources;
    size_t entryIndex = 0;
};

const char* kGameId = "j68d";
StatusRun g_run;
std::vector<StatusEntry> g_savedEntries;

std::string trimText(const std::string& s) {
    size_t b = 0;
    while (b < s.size() && (s[b] == ' ' || s[b] == '\t' || s[b] == '\r' || s[b] == '\n')) ++b;
    size_t e = s.size();
    while (e > b && (s[e - 1] == ' ' || s[e - 1] == '\t' || s[e - 1] == '\r' || s[e - 1] == '\n')) --e;
    return s.substr(b, e - b);
}

std::string jsonEscape(const std::string& s) {
    static const char* hex = "0123456789abcdef";
    std::string out;
    for (unsigned char c : s) {
        if (c == '"') out += "\\\"";
        else if (c == '\\') out += "\\\\";
        else if (c == '\n') out += "\\n";
        else if (c == '\r') out += "\\r";
        else if (c == '\t') out += "\\t";
        else if (c < 0x20) {
            out += "\\u00";
            out.push_back(hex[(c >> 4) & 0xF]);
            out.push_back(hex[c & 0xF]);
        } else {
            out.push_back(static_cast<char>(c));
        }
    }
    return out;
}

std::string base64Encode(const std::vector<uint8_t>& data) {
    static const char* table = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    size_t i = 0;
    while (i + 3 <= data.size()) {
        uint32_t n = (uint32_t(data[i]) << 16) | (uint32_t(data[i + 1]) << 8) | uint32_t(data[i + 2]);
        out.push_back(table[(n >> 18) & 63]);
        out.push_back(table[(n >> 12) & 63]);
        out.push_back(table[(n >> 6) & 63]);
        out.push_back(table[n & 63]);
        i += 3;
    }
    size_t rem = data.size() - i;
    if (rem == 1) {
        uint32_t n = uint32_t(data[i]) << 16;
        out.push_back(table[(n >> 18) & 63]);
        out.push_back(table[(n >> 12) & 63]);
        out += "==";
    } else if (rem == 2) {
        uint32_t n = (uint32_t(data[i]) << 16) | (uint32_t(data[i + 1]) << 8);
        out.push_back(table[(n >> 18) & 63]);
        out.push_back(table[(n >> 12) & 63]);
        out.push_back(table[(n >> 6) & 63]);
        out.push_back('=');
    }
    return out;
}

std::string sessionSalt() {
    try {
        val s = val::global("window")["_ugcSalt"];
        if (s.isString()) return s.as<std::string>();
    } catch (...) {}
    return std::string();
}

std::string signBody(const std::vector<uint8_t>& body) {
    std::string salt = sessionSalt();
    if (salt.empty()) return std::string();
    std::vector<uint8_t> key(salt.begin(), salt.end());
    std::vector<uint8_t> mac = hmacSha256(key, body.data(), body.size());
    return "5" + base64Encode(mac);
}

std::string cdnForBase(const std::string& base) {
    if (base.find("us.mspapis.com") != std::string::npos) return "https://ugc-us.mspcdns.com";
    return "https://ugc-eu.mspcdns.com";
}

std::string attrsUrl() {
    return g_run.base + "/profileattributes/v1/profiles/" + g_run.profileId + "/games/" + kGameId + "/attributes";
}

bool httpOk(int status) {
    return status >= 200 && status < 300;
}

bool parseOk(int status, const std::string& text, JsonValue& out) {
    if (!httpOk(status)) return false;
    return parseJson(text, out);
}

std::string httpLabel(int status) {
    if (status <= 0) return std::string();
    return " (HTTP " + std::to_string(status) + ")";
}

void httpText(const std::string& method, const std::string& url, const std::string& body, bool hasBody) {
    val m(method);
    val u(url);
    val b = hasBody ? val(body) : val::undefined();
    val a(g_run.token);
    apex_status_http(m.as_handle(), u.as_handle(), b.as_handle(), a.as_handle());
}

void getBytes(const std::string& url) {
    val u(url);
    apex_status_get_bytes(u.as_handle());
}

void putBson(const std::string& url, const std::string& signature, const std::vector<uint8_t>& body) {
    val arr = val::array();
    for (uint8_t byte : body) arr.call<void>("push", static_cast<int>(byte));
    val u(url);
    val a(g_run.token);
    val s(signature);
    apex_status_put_bson(u.as_handle(), a.as_handle(), s.as_handle(), arr.as_handle());
}

void finishFail(const std::string& message) {
    g_run.active = false;
    setStatusBusy(false);
    setStatusMessage(message);
}

void finishOk(const std::string& message) {
    g_run.active = false;
    setStatusBusy(false);
    setStatusMessage(message);
}

bool replaceWaydInAttributes(const std::string& text, const std::string& newId, std::string& out) {
    JsonValue root;
    if (!parseJson(text, root) || root.type != JsonValue::Type::Object) return false;
    JsonValue* additional = root.findMutable("additionalData");
    if (!additional) {
        JsonValue empty;
        empty.type = JsonValue::Type::Object;
        root.setField("additionalData", empty);
        additional = root.findMutable("additionalData");
    }
    if (!additional || additional->type != JsonValue::Type::Object) return false;
    JsonValue wayd;
    wayd.type = JsonValue::Type::String;
    wayd.stringValue = newId;
    additional->setField("WAYD", wayd);
    return stringifyJson(root, out);
}

std::string buildRestoreQueryBody(const std::string& profileId) {
    std::string query =
        "query GetUserUGCs($gameId: String!, $profileId: String!, $contentType: String, $page: String, $pageSize: Int) "
        "{recentUgcsByProfile(input:{gameId: $gameId, profileId: $profileId, contentType: $contentType, page: $page, pageSize: $pageSize}) "
        "{nextPage entries {id title lastEditedDate lifecycleStatus owner type commentCount privacyStatus "
        "...on Movie {duration views} reactions {reactionTypeId count} resources {type id} "
        "profile {id name membership {lastTierExpiry} avatar(preferredGameId: $gameId) {gameId}}}}}";
    return "{\"query\":\"" + jsonEscape(query) +
           "\",\"variables\":{\"gameId\":\"" + std::string(kGameId) +
           "\",\"profileId\":\"" + jsonEscape(profileId) +
           "\",\"contentType\":\"WAYD\",\"page\":\"\",\"pageSize\":50}}";
}

void fetchNextEntryText() {
    while (g_run.entryIndex < g_run.entries.size() &&
           g_run.entryIndex < g_run.entryResources.size() &&
           g_run.entryResources[g_run.entryIndex].empty()) {
        ++g_run.entryIndex;
    }
    if (g_run.entryIndex >= g_run.entries.size()) {
        g_savedEntries = g_run.entries;
        g_run.active = false;
        setStatusBusy(false);
        showRestoreList(g_run.entries);
        if (!g_run.entries.empty()) {
            setStatusMessage(std::to_string(g_run.entries.size()) + " statuses");
        }
        return;
    }
    g_run.pending = SStep::BytesDone;
    getBytes(g_run.cdn + "/" + g_run.entryResources[g_run.entryIndex]);
}

bool beginRun(SMode mode) {
    std::string token = sessionAccessToken();
    std::string pid = sessionProfileId();
    if (token.empty() || pid.empty()) {
        setStatusMessage("Login first");
        return false;
    }
    g_run = StatusRun();
    g_run.active = true;
    g_run.mode = mode;
    g_run.token = token;
    g_run.profileId = pid;
    g_run.base = sessionApiBase();
    g_run.cdn = cdnForBase(g_run.base);
    setStatusBusy(true);
    return true;
}

void onSetAttrsDone(int status, const std::string& text) {
    JsonValue data;
    std::string wayd;
    if (parseOk(status, text, data)) {
        const JsonValue* additional = data.find("additionalData");
        if (additional) {
            const JsonValue* w = additional->find("WAYD");
            if (w && w->type == JsonValue::Type::String) wayd = w->stringValue;
        }
    }
    if (wayd.empty()) {
        finishFail("No WAYD ID found on profile");
        return;
    }
    g_run.waydId = wayd;
    g_run.pending = SStep::MetaDone;
    httpText("GET", g_run.base + "/profilegeneratedcontent/v2/profiles/content/" + wayd, "", false);
}

void onSetMetaDone(int status, const std::string& text) {
    JsonValue data;
    std::string resourceId;
    std::string privacy;
    if (parseOk(status, text, data)) {
        const JsonValue* resources = data.find("resources");
        if (resources && resources->type == JsonValue::Type::Array) {
            for (const auto& r : resources->arrayValue) {
                const JsonValue* type = r.find("type");
                const JsonValue* id = r.find("id");
                if (type && id && type->asString() == "PgcV1" && id->type == JsonValue::Type::String) {
                    resourceId = id->stringValue;
                    break;
                }
            }
        }
        const JsonValue* p1 = data.find("privacy");
        const JsonValue* p2 = data.find("privacyStatus");
        if (p1 && p1->type == JsonValue::Type::String && !p1->stringValue.empty()) privacy = p1->stringValue;
        else if (p2 && p2->type == JsonValue::Type::String && !p2->stringValue.empty()) privacy = p2->stringValue;
    }
    if (resourceId.empty()) {
        finishFail("PGC resource not found");
        return;
    }
    g_run.resourceId = resourceId;
    g_run.privacy = privacy.empty() ? "Public" : privacy;
    g_run.pending = SStep::BytesDone;
    getBytes(g_run.cdn + "/" + resourceId);
}

void onGqlDone(int status, const std::string& text) {
    JsonValue data;
    if (!parseOk(status, text, data)) {
        finishFail("Restore failed" + httpLabel(status));
        return;
    }
    g_run.entries.clear();
    g_run.entryResources.clear();
    const JsonValue* recent = data.find("data") ? data.find("data")->find("recentUgcsByProfile") : nullptr;
    const JsonValue* entries = recent ? recent->find("entries") : nullptr;
    if (entries && entries->type == JsonValue::Type::Array) {
        for (const auto& item : entries->arrayValue) {
            StatusEntry entry;
            const JsonValue* id = item.find("id");
            if (id && id->type == JsonValue::Type::String) entry.id = id->stringValue;
            const JsonValue* date = item.find("lastEditedDate");
            if (date && date->type == JsonValue::Type::String) {
                entry.date = date->stringValue;
                size_t tPos = entry.date.find('T');
                if (tPos != std::string::npos) entry.date = entry.date.substr(0, tPos);
            }
            const JsonValue* reactions = item.find("reactions");
            if (reactions && reactions->type == JsonValue::Type::Array) {
                for (const auto& reaction : reactions->arrayValue) {
                    const JsonValue* rType = reaction.find("reactionTypeId");
                    if (rType && rType->asString() == "loveit") {
                        const JsonValue* count = reaction.find("count");
                        entry.loveit = count ? count->asInt(0) : 0;
                        break;
                    }
                }
            }
            std::string resourceId;
            const JsonValue* resources = item.find("resources");
            if (resources && resources->type == JsonValue::Type::Array) {
                for (const auto& r : resources->arrayValue) {
                    const JsonValue* rType = r.find("type");
                    const JsonValue* rId = r.find("id");
                    if (rType && rId && rType->asString() == "PgcV1" && rId->type == JsonValue::Type::String) {
                        resourceId = rId->stringValue;
                        break;
                    }
                }
            }
            g_run.entries.push_back(entry);
            g_run.entryResources.push_back(resourceId);
        }
    }
    if (g_run.entries.empty()) {
        g_savedEntries.clear();
        g_run.active = false;
        setStatusBusy(false);
        showRestoreList(g_run.entries);
        setStatusMessage("No previous statuses");
        return;
    }
    g_run.entryIndex = 0;
    fetchNextEntryText();
}

}

void onStatusSetClick(val) {
    if (g_run.active) return;
    std::string text;
    try {
        val input = val::global("document").call<val>("getElementById", std::string("apex-menu-status-input"));
        if (!input.isUndefined() && !input.isNull()) {
            val v = input["value"];
            if (v.isString()) text = v.as<std::string>();
        }
    } catch (...) {}
    text = trimText(text);
    if (text.empty()) {
        setStatusMessage("Enter status text");
        return;
    }
    if (sessionSalt().empty()) {
        setStatusMessage("Salt not ready");
        return;
    }
    if (!beginRun(SMode::SetStatus)) return;
    g_run.newText = text;
    g_run.pending = SStep::AttrDone;
    setStatusMessage("Updating status...");
    httpText("GET", attrsUrl(), "", false);
}

void onRestoreClick(val) {
    if (g_run.active) return;
    if (!beginRun(SMode::RestoreList)) return;
    g_run.pending = SStep::GqlDone;
    setStatusMessage("Loading statuses...");
    showRestoreLoading();
    httpText("POST", g_run.base + "/edgeugc/graphql", buildRestoreQueryBody(g_run.profileId), true);
}

void onRestoreEntryClick(val event) {
    if (g_run.active) return;
    long long index = -1;
    try {
        val current = event["currentTarget"];
        if (current.isUndefined() || current.isNull()) return;
        val dataset = current["dataset"];
        if (dataset.isUndefined() || dataset.isNull()) return;
        val v = dataset["idx"];
        if (!v.isString()) return;
        index = std::stoll(v.as<std::string>());
    } catch (...) {
        return;
    }
    if (index < 0 || size_t(index) >= g_savedEntries.size()) return;
    std::string restoreId = g_savedEntries[size_t(index)].id;
    if (restoreId.empty()) return;
    if (!beginRun(SMode::RestoreApply)) return;
    g_run.restoreId = restoreId;
    g_run.pending = SStep::AttrDone;
    setStatusMessage("Restoring status...");
    httpText("GET", attrsUrl(), "", false);
}

void onStatusHttpDone(int status, const std::string& text) {
    if (!g_run.active) return;
    switch (g_run.pending) {
        case SStep::AttrDone:
            if (g_run.mode == SMode::RestoreApply) {
                if (!httpOk(status)) {
                    finishFail("Restore failed" + httpLabel(status));
                    return;
                }
                std::string modified;
                if (!replaceWaydInAttributes(text, g_run.restoreId, modified)) {
                    finishFail("No WAYD ID found on profile");
                    return;
                }
                g_run.pending = SStep::AttrPutDone;
                httpText("PUT", attrsUrl(), modified, true);
            } else {
                onSetAttrsDone(status, text);
            }
            break;
        case SStep::MetaDone:
            onSetMetaDone(status, text);
            break;
        case SStep::BsonPutDone:
            if (httpOk(status)) {
                clearStatusInput();
                finishOk("Status updated");
            } else {
                finishFail("Status update failed" + httpLabel(status));
            }
            break;
        case SStep::GqlDone:
            onGqlDone(status, text);
            break;
        case SStep::AttrPutDone:
            if (httpOk(status)) {
                finishOk("Status restored");
            } else {
                finishFail("Restore failed" + httpLabel(status));
            }
            break;
        default:
            break;
    }
}

void onStatusBytesDone(int status, val buffer) {
    if (!g_run.active) return;
    std::vector<uint8_t> bytes;
    try {
        bytes = valToBytes(buffer);
    } catch (...) {
        bytes.clear();
    }
    if (g_run.pending != SStep::BytesDone) return;
    if (g_run.mode == SMode::RestoreList) {
        std::string text;
        if (httpOk(status) && g_run.entryIndex < g_run.entries.size() &&
            bsonFirstText(bytes, text)) {
            g_run.entries[g_run.entryIndex].text = text;
        }
        ++g_run.entryIndex;
        fetchNextEntryText();
        return;
    }
    if (g_run.mode != SMode::SetStatus) return;
    if (!httpOk(status) || bytes.empty()) {
        finishFail("CDN fetch failed" + httpLabel(status));
        return;
    }
    std::vector<uint8_t> inner;
    if (!bsonReplaceFirstText(bytes, g_run.newText, inner)) {
        finishFail("Could not read current status");
        return;
    }
    std::vector<uint8_t> outer = bsonBuildWayd(inner, g_run.privacy);
    std::string signature = signBody(outer);
    if (signature.empty()) {
        finishFail("Salt not ready");
        return;
    }
    g_run.pending = SStep::BsonPutDone;
    putBson(g_run.base + "/profilegeneratedcontent/v2/profiles/" + g_run.profileId +
                "/games/" + kGameId + "/content/" + g_run.waydId,
            signature, outer);
}

}
