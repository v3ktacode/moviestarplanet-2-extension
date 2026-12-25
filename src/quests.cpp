#include "quests.h"

#include <cmath>
#include <functional>
#include <string>
#include <unordered_set>
#include <vector>

#include <emscripten/val.h>

#include "json_value.h"
#include "menu.h"
#include "session.h"

using emscripten::val;

EM_JS(void, apex_js_http, (emscripten::EM_VAL method, emscripten::EM_VAL url, emscripten::EM_VAL body, emscripten::EM_VAL auth, emscripten::EM_VAL extraName, emscripten::EM_VAL extraValue), {
    var headers = {};
    headers['authorization'] = 'Bearer ' + Emval.toValue(auth);
    var bodyVal = Emval.toValue(body);
    var hasBody = bodyVal !== undefined && bodyVal !== null;
    if (hasBody) headers['content-type'] = 'application/json';
    var en = Emval.toValue(extraName);
    if (en) headers[en] = Emval.toValue(extraValue);
    var opts = { method: Emval.toValue(method), headers: headers };
    if (hasBody) opts.body = JSON.stringify(bodyVal);
    fetch(Emval.toValue(url), opts).then(function(res) {
        return res.text().then(function(text) {
            Module.apex_on_http_done(res.status, text);
        }, function() {
            Module.apex_on_http_done(0, '');
        });
    }, function() {
        Module.apex_on_http_done(0, '');
    });
});

EM_JS(void, apex_js_sleep, (int ms), {
    setTimeout(function() { Module.apex_on_sleep_done(); }, ms);
});

namespace apex {
namespace {

struct QuestItem {
    std::string id;
    int target = 1;
    bool needsProgress = true;
};

enum class Step {
    AfterInitialSleep,
    VipHttpDone,
    RewardsHttpDone,
    GiftInitialSleepDone,
    GiftClaimSleepDone,
    GiftClaimHttpDone,
    GiftProgressHttpDone,
    GiftCompleteSleepDone,
    GiftCompleteHttpDone,
    AfterGiftSleepDone,
    QuestsHttpDone,
    QuestProgressSleepDone,
    QuestProgressHttpDone,
    QuestStateSleepDone,
    QuestStateHttpDone,
    AfterQuestSleepDone,
    PetSleepDone,
    PetHttpDone,
};

struct QuestRun {
    bool active = false;
    std::string token;
    std::string profileId;
    std::string base;
    double speedMult = 1.0;
    int done = 0;
    Step pending = Step::AfterInitialSleep;
    bool vip = false;
    JsonValue rewards;
    bool giftIsVip = false;
    int giftRemaining = 0;
    std::vector<QuestItem> queue;
    size_t queueIndex = 0;
    int progressLeft = 0;
    size_t petIndex = 0;
};

const char* kGameId = "j68d";
QuestRun g_run;

const std::vector<std::string> kPetIds = {
    "f922447a43434c1f9e65ebdae0f3c194", "5e2e86fda70b486986ab370a60ab5641",
    "e80ab1526b0d4bd88c8d23619234969e", "5ad1d1732a184c7db2c7d90826f75b02",
    "953b2a98ee024bfeaa68697ba60a280e", "cf7bc982a67b46ec99f231169b00fd65",
    "66ff8292c1fa4d4892651c7da43af50c", "882a76f6e7f84ac08820ca103e2628d1",
    "b30198dab5dd44ab89e0aeee8bfb527f", "5d2392e07bff4344836d31d319fb74ce",
};

const std::unordered_set<std::string> kExcludedQuests = {
    "daily_open_gift_normal", "daily_open_gift_vip", "daily_pet_pets",
    "daily_spend_starcoins", "daily_spend_diamonds",
};

double randomUnit() {
    try {
        return val::global("Math").call<double>("random");
    } catch (...) {
        return 0.5;
    }
}

double parseTimeMs(const std::string& text) {
    if (text.empty()) return std::nan("");
    try {
        return val::global("Date").call<double>("parse", text);
    } catch (...) {
        return std::nan("");
    }
}

double nowMs() {
    try {
        return val::global("Date").call<double>("now");
    } catch (...) {
        return 0;
    }
}

void sleepRandom(double minSec, double maxSec) {
    double t = minSec + randomUnit() * (maxSec - minSec);
    long ms = static_cast<long>(t * 1000.0 * g_run.speedMult);
    if (ms < 0) ms = 0;
    apex_js_sleep(static_cast<int>(ms));
}

void sleepThen(Step next, double minSec, double maxSec) {
    g_run.pending = next;
    sleepRandom(minSec, maxSec);
}

void httpRequest(const std::string& method, const std::string& path, val body,
                 const std::string& extraName = "", const std::string& extraValue = "") {
    val m(method);
    val u(g_run.base + path);
    val a(g_run.token);
    val en(extraName);
    val ev(extraValue);
    apex_js_http(m.as_handle(), u.as_handle(), body.as_handle(), a.as_handle(),
                    en.as_handle(), ev.as_handle());
}

std::string profilePath(const std::string& suffix) {
    return "/profiles/" + g_run.profileId + "/games/" + kGameId + suffix;
}

void reportProgress() {
    setQuestStatus(std::to_string(g_run.done) + " done");
}

void finishRun() {
    g_run.active = false;
    setQuestRunning(false);
    setQuestStatus(std::to_string(g_run.done) + " done");
}

bool parseOk(int status, const std::string& text, JsonValue& out) {
    if (status < 200 || status >= 300) return false;
    return parseJson(text, out);
}

bool checkVip(int status, const std::string& text) {
    JsonValue data;
    if (!parseOk(status, text, data)) return false;
    if (data.type != JsonValue::Type::Array || data.arrayValue.empty()) return false;
    const JsonValue& m = data.arrayValue.front();
    const JsonValue* cur = m.find("currentTierExpiry");
    const JsonValue* last = m.find("lastTierExpiry");
    double curMs = cur ? parseTimeMs(cur->asString()) : std::nan("");
    if (std::isnan(curMs) || !(curMs > nowMs())) return false;
    if (!last || last->type != JsonValue::Type::String || last->stringValue.empty()) return true;
    double lastMs = parseTimeMs(last->stringValue);
    return std::isnan(lastMs) || curMs >= lastMs;
}

int giftRemainingFor(const std::string& rewardId) {
    const JsonValue* rewards = g_run.rewards.find("rewards");
    if (!rewards || rewards->type != JsonValue::Type::Array) return 0;
    for (const auto& r : rewards->arrayValue) {
        const JsonValue* id = r.find("id");
        if (id && id->asString() == rewardId) {
            const JsonValue* tv = r.find("targetValue");
            const JsonValue* pr = r.find("progress");
            int target = tv ? tv->asInt(0) : 0;
            int progress = pr ? pr->asInt(0) : 0;
            return target > progress ? target - progress : 0;
        }
    }
    return 0;
}

std::string giftRewardId() {
    return g_run.giftIsVip ? "daily_pickup_vip" : "daily_pickup";
}

std::string giftQuestId() {
    return g_run.giftIsVip ? "daily_open_gift_vip" : "daily_open_gift_normal";
}

void startGiftClaim() {
    sleepThen(Step::GiftClaimSleepDone, 1.5, 3.0);
}

void startRewards();

void afterGift() {
    if (!g_run.giftIsVip && g_run.vip) {
        g_run.giftIsVip = true;
        g_run.giftRemaining = giftRemainingFor(giftRewardId());
        if (g_run.giftRemaining > 0) {
            sleepThen(Step::GiftInitialSleepDone, 2.0, 4.0);
        } else {
            sleepThen(Step::AfterGiftSleepDone, 1.0, 2.5);
        }
        return;
    }
    sleepThen(Step::AfterGiftSleepDone, 1.0, 2.5);
}

void startRewards() {
    g_run.pending = Step::RewardsHttpDone;
    httpRequest("GET", "/timelimitedrewards/v2" + profilePath("/rewards?state=active"), val::undefined());
}

void startPetLoop() {
    g_run.petIndex = 0;
    if (g_run.petIndex >= kPetIds.size()) {
        finishRun();
        return;
    }
    sleepThen(Step::PetSleepDone, 0.8, 2.0);
}

void startNextQuest() {
    if (g_run.queueIndex >= g_run.queue.size()) {
        sleepThen(Step::AfterQuestSleepDone, 2.0, 4.0);
        return;
    }
    const QuestItem& q = g_run.queue[g_run.queueIndex];
    if (q.needsProgress) {
        g_run.progressLeft = q.target;
        sleepThen(Step::QuestProgressSleepDone, 0.5, 1.2);
    } else {
        sleepThen(Step::QuestStateSleepDone, 0.8, 1.5);
    }
}

void collectLeaves(const JsonValue& node, std::vector<QuestItem>& out) {
    const JsonValue* children = node.find("children");
    bool hasChildren = children && children->type == JsonValue::Type::Array && !children->arrayValue.empty();
    const JsonValue* id = node.find("definitionId");
    const JsonValue* state = node.find("state");
    if (id && state && id->type == JsonValue::Type::String && state->asString() == "Active" && !hasChildren) {
        const JsonValue* target = node.find("target");
        const JsonValue* progress = node.find("progress");
        QuestItem item;
        item.id = id->stringValue;
        item.target = target ? target->asInt(1) : 1;
        int prog = progress ? progress->asInt(0) : 0;
        item.needsProgress = prog < item.target;
        out.push_back(item);
    }
    if (hasChildren) {
        for (const auto& child : children->arrayValue) collectLeaves(child, out);
    }
}

void onRewardsDone(int status, const std::string& text) {
    JsonValue data;
    if (parseOk(status, text, data)) g_run.rewards = data;
    g_run.giftIsVip = false;
    g_run.giftRemaining = giftRemainingFor(giftRewardId());
    if (g_run.giftRemaining > 0) {
        sleepThen(Step::GiftInitialSleepDone, 2.0, 4.0);
    } else {
        afterGift();
    }
}

void onQuestsDone(int status, const std::string& text) {
    g_run.queue.clear();
    JsonValue data;
    if (parseOk(status, text, data)) {
        const JsonValue* quests = data.find("quests");
        if (quests && quests->type == JsonValue::Type::Array) {
            std::vector<QuestItem> leaves;
            for (const auto& q : quests->arrayValue) collectLeaves(q, leaves);
            for (const auto& item : leaves) {
                if (kExcludedQuests.find(item.id) == kExcludedQuests.end()) g_run.queue.push_back(item);
            }
        }
    }
    g_run.queueIndex = 0;
    startNextQuest();
}

}

void onQuestsClick(val) {
    if (g_run.active) return;
    std::string token = sessionAccessToken();
    std::string pid = sessionProfileId();
    if (token.empty() || pid.empty()) {
        setQuestStatus("Login first");
        return;
    }
    double mult = 1.0;
    try {
        val sel = val::global("document").call<val>("getElementById", std::string("apex-menu-speed"));
        val v = sel["value"];
        if (v.isString()) mult = std::stod(v.as<std::string>());
    } catch (...) {
        mult = 1.0;
    }
    if (!(mult > 0)) mult = 1.0;
    g_run = QuestRun();
    g_run.active = true;
    g_run.token = token;
    g_run.profileId = pid;
    g_run.base = sessionApiBase();
    g_run.speedMult = mult;
    setQuestRunning(true);
    setQuestStatus("0 done");
    sleepThen(Step::AfterInitialSleep, 1.2, 2.4);
}

void onHttpDone(int status, const std::string& text) {
    if (!g_run.active) return;
    bool ok = status >= 200 && status < 300;
    switch (g_run.pending) {
        case Step::VipHttpDone:
            g_run.vip = checkVip(status, text);
            startRewards();
            break;
        case Step::RewardsHttpDone:
            onRewardsDone(status, text);
            break;
        case Step::GiftClaimHttpDone: {
            val body = val::object();
            body.set("progress", 1);
            g_run.pending = Step::GiftProgressHttpDone;
            httpRequest("PUT", "/quests/v2" + profilePath("/quests/" + giftQuestId() + "/progress"), body);
            break;
        }
        case Step::GiftProgressHttpDone:
            g_run.giftRemaining -= 1;
            if (g_run.giftRemaining > 0) {
                startGiftClaim();
            } else {
                sleepThen(Step::GiftCompleteSleepDone, 0.5, 1.0);
            }
            break;
        case Step::GiftCompleteHttpDone:
            if (ok) {
                g_run.done += 1;
                reportProgress();
            }
            afterGift();
            break;
        case Step::QuestsHttpDone:
            onQuestsDone(status, text);
            break;
        case Step::QuestProgressHttpDone:
            g_run.progressLeft -= 1;
            if (g_run.progressLeft > 0) {
                sleepThen(Step::QuestProgressSleepDone, 0.5, 1.2);
            } else {
                sleepThen(Step::QuestStateSleepDone, 0.8, 1.5);
            }
            break;
        case Step::QuestStateHttpDone:
            if (ok) {
                g_run.done += 1;
                reportProgress();
            }
            sleepThen(Step::AfterQuestSleepDone, 1.0, 3.0);
            break;
        case Step::PetHttpDone:
            g_run.petIndex += 1;
            if (g_run.petIndex >= kPetIds.size()) {
                finishRun();
            } else {
                sleepThen(Step::PetSleepDone, 0.8, 2.0);
            }
            break;
        default:
            break;
    }
}

void onSleepDone() {
    if (!g_run.active) return;
    switch (g_run.pending) {
        case Step::AfterInitialSleep:
            g_run.pending = Step::VipHttpDone;
            httpRequest("GET", "/profilememberships/v1/memberships/summary/profiles/" + g_run.profileId,
                        val::undefined(), "skip-not-found-items", "true");
            break;
        case Step::GiftInitialSleepDone:
            startGiftClaim();
            break;
        case Step::GiftClaimSleepDone: {
            val body = val::object();
            body.set("state", std::string("Claimed"));
            g_run.pending = Step::GiftClaimHttpDone;
            httpRequest("PUT", "/timelimitedrewards/v2" + profilePath("/rewards/" + giftRewardId()), body);
            break;
        }
        case Step::GiftCompleteSleepDone: {
            val body = val::object();
            body.set("state", std::string("Complete"));
            g_run.pending = Step::GiftCompleteHttpDone;
            httpRequest("PUT", "/quests/v2" + profilePath("/quests/" + giftQuestId() + "/state"), body);
            break;
        }
        case Step::AfterGiftSleepDone:
            g_run.pending = Step::QuestsHttpDone;
            httpRequest("GET", "/quests/v2" + profilePath("/quests?questType=EventQuest&questType=StaticDailyQuest&questType=RandomDailyQuest"),
                        val::undefined());
            break;
        case Step::QuestProgressSleepDone: {
            val body = val::object();
            body.set("progress", 1);
            g_run.pending = Step::QuestProgressHttpDone;
            httpRequest("PUT", "/quests/v2" + profilePath("/quests/" + g_run.queue[g_run.queueIndex].id + "/progress"), body);
            break;
        }
        case Step::QuestStateSleepDone: {
            val body = val::object();
            body.set("state", std::string("Complete"));
            g_run.pending = Step::QuestStateHttpDone;
            httpRequest("PUT", "/quests/v2" + profilePath("/quests/" + g_run.queue[g_run.queueIndex].id + "/state"), body);
            break;
        }
        case Step::AfterQuestSleepDone:
            if (g_run.pending == Step::AfterQuestSleepDone && g_run.queueIndex < g_run.queue.size()) {
                g_run.queueIndex += 1;
                startNextQuest();
            } else {
                startPetLoop();
            }
            break;
        case Step::PetSleepDone: {
            val body = val::object();
            body.set("profileId", g_run.profileId);
            body.set("gameId", std::string(kGameId));
            g_run.pending = Step::PetHttpDone;
            httpRequest("POST", "/pets/v1/pets/" + kPetIds[g_run.petIndex] + "/interactions", body);
            break;
        }
        default:
            break;
    }
}

}
