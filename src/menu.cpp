#include "menu.h"

#include <cmath>
#include <string>

#include <emscripten/val.h>

#include "session.h"

using emscripten::val;

namespace apex {
namespace {

bool g_minimized = false;
bool g_minLoaded = false;
bool g_dragging = false;
bool g_dragIsBubble = false;
bool g_moved = false;
double g_offX = 0;
double g_offY = 0;
double g_startX = 0;
double g_startY = 0;
const double kMenuZoom = 0.8;

const char* kMinusSvg = "<svg width=\"10\" height=\"10\" viewBox=\"0 0 24 24\" fill=\"none\" stroke=\"currentColor\" stroke-width=\"2.5\" stroke-linecap=\"round\"><line x1=\"5\" y1=\"12\" x2=\"19\" y2=\"12\"/></svg>";
const char* kPlusSvg = "<svg width=\"10\" height=\"10\" viewBox=\"0 0 24 24\" fill=\"none\" stroke=\"currentColor\" stroke-width=\"2.5\" stroke-linecap=\"round\"><line x1=\"12\" y1=\"5\" x2=\"12\" y2=\"19\"/><line x1=\"5\" y1=\"12\" x2=\"19\" y2=\"12\"/></svg>";
const char* kCloseSvg = "<svg width=\"10\" height=\"10\" viewBox=\"0 0 24 24\" fill=\"none\" stroke=\"currentColor\" stroke-width=\"2.5\" stroke-linecap=\"round\"><line x1=\"17\" y1=\"7\" x2=\"7\" y2=\"17\"/><line x1=\"7\" y1=\"7\" x2=\"17\" y2=\"17\"/></svg>";
const char* kHeartSvg = "<svg width=\"11\" height=\"11\" viewBox=\"0 0 24 24\" fill=\"currentColor\" stroke=\"currentColor\" stroke-width=\"1.5\" stroke-linecap=\"round\" stroke-linejoin=\"round\"><path d=\"M20.84 4.61a5.5 5.5 0 0 0-7.78 0L12 5.67l-1.06-1.06a5.5 5.5 0 0 0-7.78 7.78l1.06 1.06L12 21.23l7.78-7.78 1.06-1.06a5.5 5.5 0 0 0 0-7.78z\"/></svg>";
const char* kRestoreSvg = "<svg width=\"13\" height=\"13\" viewBox=\"0 0 24 24\" fill=\"none\" stroke=\"currentColor\" stroke-width=\"1.5\" stroke-linecap=\"round\" stroke-linejoin=\"round\"><path d=\"M3 12a9 9 0 1 0 3-6.7L3 8\"/><path d=\"M3 3v5h5\"/></svg>";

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

val byId(const char* id) {
    try {
        return val::global("document").call<val>("getElementById", std::string(id));
    } catch (...) {
        return val::undefined();
    }
}

val dragElement(val) {
    val el = byId(g_dragIsBubble ? "apex-menu-bubble" : "apex-menu");
    return el;
}

void applyState(bool on) {
    val sw = byId("apex-menu-switch");
    val knob = byId("apex-menu-knob");
    try {
        if (!sw.isUndefined() && !sw.isNull()) {
            sw["style"].set("background", std::string(on ? "rgba(245,158,11,0.08)" : "rgba(255,255,255,0.06)"));
            sw["style"].set("borderColor", std::string(on ? "rgba(245,158,11,0.22)" : "rgba(255,255,255,0.14)"));
            sw["style"].set("boxShadow", std::string(on
                ? "inset 0 1px 0 rgba(255,255,255,0.12),inset 0 -1px 0 rgba(0,0,0,0.15),0 0 12px rgba(245,158,11,0.14)"
                : "inset 0 1px 0 rgba(255,255,255,0.08),inset 0 -1px 0 rgba(0,0,0,0.20)"));
        }
    } catch (...) {}
    try {
        if (!knob.isUndefined() && !knob.isNull()) {
            knob["style"].set("left", std::string(on ? "16px" : "2px"));
            knob["style"].set("background", std::string(on ? "#f59e0b" : "rgba(255,255,255,0.55)"));
            knob["style"].set("boxShadow", std::string(on
                ? "0 1px 3px rgba(0,0,0,0.5),0 0 8px rgba(245,158,11,0.14),inset 0 1px 0 rgba(255,255,255,0.3)"
                : "0 1px 3px rgba(0,0,0,0.4),inset 0 1px 0 rgba(255,255,255,0.2)"));
        }
    } catch (...) {}
}

void applyMinimized() {
    val scroll = byId("apex-menu-scroll");
    try {
        if (!scroll.isUndefined() && !scroll.isNull())
            scroll["style"].set("display", std::string(g_minimized ? "none" : "flex"));
    } catch (...) {}
    val btn = byId("apex-menu-min-btn");
    try {
        if (!btn.isUndefined() && !btn.isNull())
            btn.set("innerHTML", std::string(g_minimized ? kPlusSvg : kMinusSvg));
    } catch (...) {}
}

void loadMinimized() {
    if (g_minLoaded) return;
    g_minLoaded = true;
    g_minimized = lsGet("ugcMenuMinimized") == "1";
}

val makeButton(val doc, const char* id, const char* glyph) {
    val btn = doc.call<val>("createElement", std::string("button"));
    btn.set("id", std::string(id));
    btn.set("innerHTML", std::string(glyph));
    btn["style"].set("cssText", std::string(
        "width:28px;height:28px;border-radius:6px;flex:none;padding:0;box-sizing:border-box;"
        "border:1px solid rgba(255,255,255,0.08);background:rgba(255,255,255,0.03);"
        "backdrop-filter:blur(8px) saturate(140%);-webkit-backdrop-filter:blur(8px) saturate(140%);"
        "box-shadow:inset 0 1px 0 rgba(255,255,255,0.08),inset 0 -1px 0 rgba(0,0,0,0.15);"
        "color:#5a5570;display:flex;align-items:center;justify-content:center;"
        "cursor:pointer;outline:none;transition:background 0.14s,border-color 0.14s,color 0.14s,box-shadow 0.14s"));
    return btn;
}

}

void setQuestStatus(const std::string& text) {
    val el = byId("apex-menu-quest-status");
    try {
        if (!el.isUndefined() && !el.isNull()) el.set("textContent", text);
    } catch (...) {}
}

void setQuestRunning(bool running) {
    val btn = byId("apex-menu-quest-btn");
    try {
        if (!btn.isUndefined() && !btn.isNull()) {
            btn.set("disabled", val(running));
            btn["style"].set("opacity", std::string(running ? "0.55" : "1"));
            val lab = byId("apex-menu-quest-label");
            val target = (!lab.isUndefined() && !lab.isNull()) ? lab : btn;
            target.set("textContent", std::string(running ? "Running..." : "Run All Quests"));
        }
    } catch (...) {}
}

void onQuestSpeedChange(val event) {
    try {
        val v = event["target"]["value"];
        if (v.isString()) lsSet("ugcQuestSpeed", v.as<std::string>());
    } catch (...) {}
}

void setStatusMessage(const std::string& text) {
    val el = byId("apex-menu-status-msg");
    try {
        if (!el.isUndefined() && !el.isNull()) el.set("textContent", text);
    } catch (...) {}
}

void setStatusBusy(bool busy) {
    const char* ids[3] = {"apex-menu-status-input", "apex-menu-status-btn", "apex-menu-restore-btn"};
    for (const char* id : ids) {
        val el = byId(id);
        try {
            if (!el.isUndefined() && !el.isNull()) {
                el.set("disabled", val(busy));
                el["style"].set("opacity", std::string(busy ? "0.55" : "1"));
            }
        } catch (...) {}
    }
}

void clearStatusInput() {
    val el = byId("apex-menu-status-input");
    try {
        if (!el.isUndefined() && !el.isNull()) el.set("value", std::string(""));
    } catch (...) {}
}

void showRestoreLoading() {
    val list = byId("apex-menu-restore-list");
    try {
        if (list.isUndefined() || list.isNull()) return;
        list["style"].set("display", "flex");
        list.set("innerHTML", std::string(""));
        val doc = val::global("document");
        val msg = doc.call<val>("createElement", std::string("div"));
        msg.set("textContent", std::string("Loading statuses..."));
        msg["style"].set("cssText", std::string("font-size:11px;color:#7c7a8c;padding:6px 2px"));
        list.call<void>("appendChild", msg);
    } catch (...) {}
}

void showRestoreList(const std::vector<StatusEntry>& entries) {
    val list = byId("apex-menu-restore-list");
    try {
        if (list.isUndefined() || list.isNull()) return;
        list["style"].set("display", entries.empty() ? "none" : "flex");
        list.set("innerHTML", std::string(""));
        val doc = val::global("document");
        for (size_t i = 0; i < entries.size(); ++i) {
            const StatusEntry& entry = entries[i];
            val row = doc.call<val>("createElement", std::string("div"));
            row["style"].set("cssText", std::string(
                "display:flex;align-items:center;gap:6px;padding:8px 4px;box-sizing:border-box;"
                "border-bottom:1px solid rgba(255,255,255,0.06)"));
            val textCol = doc.call<val>("createElement", std::string("div"));
            textCol["style"].set("cssText", std::string(
                "display:flex;flex-direction:column;gap:3px;flex:1;min-width:0"));
            val textEl = doc.call<val>("createElement", std::string("span"));
            std::string shown = entry.text.empty() ? "(no text)" : entry.text;
            textEl.set("textContent", shown);
            textEl.set("title", shown);
            textEl["style"].set("cssText", std::string(
                "display:block;font-size:12px;color:#f0eee8;line-height:1.3;"
                "white-space:nowrap;overflow:hidden;text-overflow:ellipsis"));
            val meta = doc.call<val>("createElement", std::string("span"));
            meta["style"].set("cssText", std::string(
                "display:flex;align-items:center;gap:6px;"
                "font-family:'Geist Mono',ui-monospace,'Cascadia Mono',Consolas,monospace;"
                "font-size:10px;line-height:1.3;color:#5a5570"));
            val heartEl = doc.call<val>("createElement", std::string("span"));
            heartEl.set("innerHTML", std::string(kHeartSvg));
            heartEl["style"].set("cssText", std::string(
                "color:#f59e0b;display:inline-flex;align-items:center;line-height:1"));
            meta.call<void>("appendChild", heartEl);
            val countEl = doc.call<val>("createElement", std::string("span"));
            countEl.set("textContent", std::to_string(entry.loveit));
            meta.call<void>("appendChild", countEl);
            if (!entry.date.empty()) {
                val sep = doc.call<val>("createElement", std::string("span"));
                sep.set("textContent", std::string("\xC2\xB7"));
                sep["style"].set("cssText", std::string("color:#38344a"));
                meta.call<void>("appendChild", sep);
                val dateEl = doc.call<val>("createElement", std::string("span"));
                dateEl.set("textContent", entry.date);
                meta.call<void>("appendChild", dateEl);
            }
            textCol.call<void>("appendChild", textEl);
            textCol.call<void>("appendChild", meta);
            val btn = doc.call<val>("createElement", std::string("button"));
            btn.set("className", std::string("apex-restore-btn"));
            btn.set("title", std::string("Restore this status"));
            btn.set("innerHTML", std::string(kRestoreSvg));
            btn.call<void>("setAttribute", std::string("data-idx"), std::to_string(i));
            btn["style"].set("cssText", std::string(
                "flex:none;width:32px;height:32px;padding:0;border-radius:6px;cursor:pointer;outline:none;"
                "display:flex;align-items:center;justify-content:center;flex-shrink:0;"
                "background:rgba(245,158,11,0.08);color:#f59e0b;"
                "border:1px solid rgba(245,158,11,0.22);"
                "transition:background 0.12s,border-color 0.12s"));
            btn.call<void>("addEventListener", std::string("click"), val::module_property("onRestoreEntryClick"));
            row.call<void>("appendChild", textCol);
            row.call<void>("appendChild", btn);
            list.call<void>("appendChild", row);
        }
    } catch (...) {}
}

void onMenuToggle(val) {
    if (g_moved) {
        g_moved = false;
        return;
    }
    bool on = !waydEditEnabled();
    setWaydEditEnabled(on);
    applyState(on);
}

void onMenuMinimize(val) {
    loadMinimized();
    g_minimized = !g_minimized;
    lsSet("ugcMenuMinimized", g_minimized ? "1" : "0");
    applyMinimized();
}

void onMenuClose(val) {
    val panel = byId("apex-menu");
    val bubble = byId("apex-menu-bubble");
    try {
        val rect = panel.call<val>("getBoundingClientRect");
        double left = rect["left"].as<double>();
        double top = rect["top"].as<double>();
        bubble["style"].set("left", std::to_string((int)left) + "px");
        bubble["style"].set("top", std::to_string((int)top) + "px");
    } catch (...) {}
    try {
        panel["style"].set("display", std::string("none"));
    } catch (...) {}
    try {
        bubble["style"].set("display", std::string("flex"));
    } catch (...) {}
}

void onMenuBubbleClick(val) {
    if (g_moved) {
        g_moved = false;
        return;
    }
    val panel = byId("apex-menu");
    val bubble = byId("apex-menu-bubble");
    try {
        bubble["style"].set("display", std::string("none"));
    } catch (...) {}
    try {
        panel["style"].set("display", std::string("flex"));
    } catch (...) {}
}

void onMenuPointerDown(val event) {
    try {
        std::string tid;
        val t = event["target"];
        if (!t.isUndefined() && !t.isNull()) {
            val idv = t["id"];
            if (idv.isString()) tid = idv.as<std::string>();
        }
        if (tid == "apex-menu-min-btn" || tid == "apex-menu-close-btn" || tid == "apex-menu-status-input") return;
        val el = event["currentTarget"];
        if (el.isUndefined() || el.isNull()) return;
        g_dragIsBubble = false;
        try {
            val idv = el["id"];
            if (idv.isString() && idv.as<std::string>() == "apex-menu-bubble") g_dragIsBubble = true;
        } catch (...) {}
        double cx = event["clientX"].as<double>();
        double cy = event["clientY"].as<double>();
        val targetEl = dragElement(event);
        val rect = targetEl.call<val>("getBoundingClientRect");
        double left = rect["left"].as<double>();
        double top = rect["top"].as<double>();
        g_offX = cx - left;
        g_offY = cy - top;
        g_startX = cx;
        g_startY = cy;
        g_moved = false;
        g_dragging = true;
        try {
            el["style"].set("cursor", std::string("grabbing"));
        } catch (...) {}
    } catch (...) {}
}

void onMenuPointerMove(val event) {
    if (!g_dragging) return;
    try {
        double cx = event["clientX"].as<double>();
        double cy = event["clientY"].as<double>();
        if (std::abs(cx - g_startX) > 3 || std::abs(cy - g_startY) > 3) g_moved = true;
        val el = dragElement(event);
        if (el.isUndefined() || el.isNull()) return;
        double zoom = g_dragIsBubble ? 1.0 : kMenuZoom;
        double nl = (cx - g_offX) / zoom;
        double nt = (cy - g_offY) / zoom;
        if (nl < 0) nl = 0;
        if (nt < 0) nt = 0;
        el["style"].set("left", std::to_string((int)nl) + "px");
        el["style"].set("top", std::to_string((int)nt) + "px");
    } catch (...) {}
}

void onMenuPointerUp(val) {
    if (!g_dragging) return;
    g_dragging = false;
    try {
        val el = dragElement(val::undefined());
        if (!el.isUndefined() && !el.isNull()) {
            el["style"].set("cursor", std::string(g_dragIsBubble ? "pointer" : "grab"));
        }
    } catch (...) {}
}

void createMenu() {
    try {
        val doc = val::global("document");
        val root = doc["body"];
        if (root.isUndefined() || root.isNull()) root = doc["documentElement"];
        if (root.isUndefined() || root.isNull()) return;
        val old = byId("apex-menu");
        if (!old.isUndefined() && !old.isNull()) {
            val parent = old["parentNode"];
            if (!parent.isUndefined() && !parent.isNull()) parent.call<void>("removeChild", old);
        }
        val oldBubble = byId("apex-menu-bubble");
        if (!oldBubble.isUndefined() && !oldBubble.isNull()) {
            val parent = oldBubble["parentNode"];
            if (!parent.isUndefined() && !parent.isNull()) parent.call<void>("removeChild", oldBubble);
        }
        try {
            val styleEl = byId("apex-menu-style");
            if (styleEl.isUndefined() || styleEl.isNull()) {
                val styleNode = doc.call<val>("createElement", std::string("style"));
                styleNode.set("id", std::string("apex-menu-style"));
                styleNode.set("textContent", std::string(
                    "@keyframes apex-in{from{opacity:0;transform:scale(.96) translateY(-10px)}to{opacity:1;transform:none}}"
                    "#apex-menu-scroll::-webkit-scrollbar,#apex-menu-restore-list::-webkit-scrollbar{width:5px}"
                    "#apex-menu-scroll::-webkit-scrollbar-track,#apex-menu-restore-list::-webkit-scrollbar-track{background:transparent}"
                    "#apex-menu-scroll::-webkit-scrollbar-thumb,#apex-menu-restore-list::-webkit-scrollbar-thumb{background:rgba(255,255,255,0.16);border-radius:3px}"
                    "#apex-menu-scroll::-webkit-scrollbar-thumb:hover,#apex-menu-restore-list::-webkit-scrollbar-thumb:hover{background:rgba(255,255,255,0.30)}"
                    "#apex-menu-scroll,#apex-menu-restore-list{scrollbar-width:thin;scrollbar-color:rgba(255,255,255,0.16) transparent}"
                    "#apex-menu-status-input::placeholder{color:#5a5570}"
                    "#apex-menu-status-input:focus,#apex-menu-speed:focus{border-color:rgba(245,158,11,0.22);box-shadow:0 0 0 3px rgba(245,158,11,0.14)}"
                    "#apex-menu-min-btn:hover,#apex-menu-close-btn:hover{background:rgba(255,255,255,0.09);border-color:rgba(255,255,255,0.20);color:#f0eee8}"
                    "#apex-menu-quest-btn:hover{border-color:rgba(245,158,11,0.50)}"
                    "#apex-menu-status-btn:hover,#apex-menu-restore-btn:hover{border-color:rgba(245,158,11,0.50)}"
                    ".apex-restore-btn:hover{border-color:#f59e0b;background:rgba(245,158,11,0.14)}"));
                val head = doc["head"];
                if (!head.isUndefined() && !head.isNull()) head.call<void>("appendChild", styleNode);
            }
        } catch (...) {}
        try {
            val fonts = byId("apex-fonts");
            if (fonts.isUndefined() || fonts.isNull()) {
                val link = doc.call<val>("createElement", std::string("link"));
                link.set("id", std::string("apex-fonts"));
                link.set("rel", std::string("stylesheet"));
                link.set("href", std::string("https://fonts.googleapis.com/css2?family=Inter:wght@300;400;500;600;700&family=Geist+Mono:wght@400;500&display=swap"));
                val head = doc["head"];
                if (!head.isUndefined() && !head.isNull()) head.call<void>("appendChild", link);
            }
        } catch (...) {}
        loadMinimized();
        bool on = waydEditEnabled();
        const std::string sans = "'Inter',-apple-system,BlinkMacSystemFont,'Segoe UI',Roboto,Helvetica,Arial,sans-serif";
        const std::string mono = "'Geist Mono',ui-monospace,'Cascadia Mono',Consolas,monospace";

        auto makeApexButton = [&](const char* id, const char* text, bool okVariant, const char* labelId) {
            val btn = doc.call<val>("createElement", std::string("button"));
            if (id[0] != '\0') btn.set("id", std::string(id));
            std::string css =
                "display:flex;align-items:center;justify-content:center;gap:7px;flex:1;"
                "padding:9px 14px;border-radius:8px;cursor:pointer;outline:none;position:relative;"
                "overflow:hidden;box-sizing:border-box;font-family:" + sans +
                ";font-size:11.5px;font-weight:500;letter-spacing:0.02em;"
                "backdrop-filter:blur(12px) saturate(140%);-webkit-backdrop-filter:blur(12px) saturate(140%);"
                "box-shadow:inset 0 1px 0 rgba(255,255,255,0.12),inset 0 -1px 0 rgba(0,0,0,0.15);"
                "transition:background 0.18s,border-color 0.18s,box-shadow 0.18s,transform 0.12s,opacity 0.15s;";
            css += okVariant
                ? "background:rgba(74,222,128,0.10);border:1px solid rgba(74,222,128,0.28);color:#4ade80;"
                : "background:rgba(255,255,255,0.06);border:1px solid rgba(255,255,255,0.14);color:#f59e0b;";
            btn["style"].set("cssText", css);
            val hl = doc.call<val>("createElement", std::string("span"));
            hl["style"].set("cssText", std::string(
                "position:absolute;top:0;left:0;right:0;height:50%;pointer-events:none;"
                "border-radius:8px 8px 0 0;"
                "background:linear-gradient(180deg,rgba(255,255,255,0.10) 0%,rgba(255,255,255,0) 100%)"));
            btn.call<void>("appendChild", hl);
            val lab = doc.call<val>("createElement", std::string("span"));
            if (labelId[0] != '\0') lab.set("id", std::string(labelId));
            lab.set("textContent", std::string(text));
            lab["style"].set("cssText", std::string("pointer-events:none;position:relative"));
            btn.call<void>("appendChild", lab);
            return btn;
        };

        val panel = doc.call<val>("createElement", std::string("div"));
        panel.set("id", std::string("apex-menu"));
        panel["style"].set("cssText", std::string(
            "position:fixed;top:16px;left:16px;width:340px;max-width:calc(100vw - 24px);zoom:0.8;"
            "max-height:calc(100vh - 32px);z-index:2147483647;"
            "background:#080810;border:1px solid rgba(245,158,11,0.10);border-radius:12px;"
            "box-shadow:0 0 0 1px rgba(245,158,11,0.14) inset,0 32px 80px rgba(0,0,0,0.85),0 8px 24px rgba(0,0,0,0.5),0 0 60px rgba(245,158,11,0.08);"
            "font-family:" + sans + ";color:#f0eee8;"
            "display:flex;flex-direction:column;overflow:hidden;box-sizing:border-box;"
            "animation:apex-in 0.24s cubic-bezier(0.16,1,0.3,1) both;"
            "user-select:none"));
        panel.call<void>("addEventListener", std::string("pointerdown"), val::module_property("onMenuPointerDown"));
        panel.call<void>("addEventListener", std::string("pointermove"), val::module_property("onMenuPointerMove"));
        panel.call<void>("addEventListener", std::string("pointerup"), val::module_property("onMenuPointerUp"));

        val accentBar = doc.call<val>("createElement", std::string("div"));
        accentBar["style"].set("cssText", std::string(
            "position:absolute;left:0;top:0;bottom:0;width:2px;pointer-events:none;opacity:0.6;z-index:1;"
            "background:linear-gradient(180deg,transparent 0%,#f59e0b 30%,rgba(245,158,11,0.22) 70%,transparent 100%)"));
        panel.call<void>("appendChild", accentBar);
        val topLine = doc.call<val>("createElement", std::string("div"));
        topLine["style"].set("cssText", std::string(
            "position:absolute;left:0;right:0;top:0;height:1px;pointer-events:none;opacity:0.6;z-index:1;"
            "background:linear-gradient(90deg,transparent 0%,rgba(245,158,11,0.22) 50%,transparent 100%)"));
        panel.call<void>("appendChild", topLine);

        val topbar = doc.call<val>("createElement", std::string("div"));
        topbar.set("id", std::string("apex-menu-topbar"));
        topbar["style"].set("cssText", std::string(
            "display:flex;align-items:center;justify-content:space-between;padding:0 14px;height:52px;"
            "width:100%;box-sizing:border-box;flex-shrink:0;position:relative;z-index:2;"
            "background:rgba(255,255,255,0.03);backdrop-filter:blur(14px) saturate(140%);"
            "-webkit-backdrop-filter:blur(14px) saturate(140%);"
            "border-bottom:1px solid rgba(255,255,255,0.06);"
            "box-shadow:inset 0 1px 0 rgba(255,255,255,0.08);cursor:grab;touch-action:none"));
        val titleCol = doc.call<val>("createElement", std::string("div"));
        titleCol["style"].set("cssText", std::string(
            "display:flex;flex-direction:column;justify-content:center;gap:2px;flex:1;min-width:0"));
        val titleRow = doc.call<val>("createElement", std::string("div"));
        titleRow["style"].set("cssText", std::string("display:flex;align-items:center;gap:7px"));
        val title = doc.call<val>("createElement", std::string("span"));
        title.set("textContent", std::string("APEX"));
        title["style"].set("cssText", std::string(
            "font-family:" + sans + ";font-size:13px;font-weight:700;letter-spacing:0.16em;color:#f59e0b"));
        val badge = doc.call<val>("createElement", std::string("span"));
        badge.set("textContent", std::string("v1"));
        badge["style"].set("cssText", std::string(
            "font-family:" + mono + ";font-size:9px;color:#5a5570;letter-spacing:0.05em;"
            "background:rgba(255,255,255,0.04);border:1px solid rgba(255,255,255,0.06);"
            "border-radius:3px;padding:1px 5px"));
        titleRow.call<void>("appendChild", title);
        titleRow.call<void>("appendChild", badge);
        val subtitle = doc.call<val>("createElement", std::string("span"));
        subtitle.set("textContent", std::string("MSP2 Toolkit"));
        subtitle["style"].set("cssText", std::string(
            "font-family:" + sans + ";font-size:10px;color:#5a5570;letter-spacing:0.01em;line-height:1"));
        titleCol.call<void>("appendChild", titleRow);
        titleCol.call<void>("appendChild", subtitle);
        val winBtns = doc.call<val>("createElement", std::string("div"));
        winBtns["style"].set("cssText", std::string("display:flex;gap:5px;flex-shrink:0"));
        val minBtn = makeButton(doc, "apex-menu-min-btn", g_minimized ? kPlusSvg : kMinusSvg);
        minBtn.call<void>("addEventListener", std::string("click"), val::module_property("onMenuMinimize"));
        val closeBtn = makeButton(doc, "apex-menu-close-btn", kCloseSvg);
        closeBtn.call<void>("addEventListener", std::string("click"), val::module_property("onMenuClose"));
        winBtns.call<void>("appendChild", minBtn);
        winBtns.call<void>("appendChild", closeBtn);
        topbar.call<void>("appendChild", titleCol);
        topbar.call<void>("appendChild", winBtns);
        panel.call<void>("appendChild", topbar);

        val scroll = doc.call<val>("createElement", std::string("div"));
        scroll.set("id", std::string("apex-menu-scroll"));
        scroll["style"].set("cssText", std::string(
            "display:" + std::string(g_minimized ? "none" : "flex") +
            ";flex-direction:column;flex:1;min-height:0;overflow-y:auto;"
            "padding:0 14px;box-sizing:border-box;position:relative;z-index:2;touch-action:pan-y"));
        panel.call<void>("appendChild", scroll);

        val bodyRow = doc.call<val>("createElement", std::string("div"));
        bodyRow.set("id", std::string("apex-menu-body"));
        bodyRow["style"].set("cssText", std::string(
            "display:flex;flex-direction:column;align-items:stretch;gap:8px;"
            "padding:12px 0;border-bottom:1px solid rgba(255,255,255,0.06);"
            "box-sizing:border-box;cursor:pointer"));
        bodyRow.call<void>("addEventListener", std::string("click"), val::module_property("onMenuToggle"));
        val copy = doc.call<val>("createElement", std::string("div"));
        copy["style"].set("cssText", std::string("width:100%;min-width:0;box-sizing:border-box"));
        val label = doc.call<val>("createElement", std::string("div"));
        label.set("id", std::string("apex-menu-label"));
        label.set("textContent", std::string("Safe WAYD Updater"));
        label["style"].set("cssText", std::string(
            "font-family:" + sans + ";font-size:12px;font-weight:600;color:#f0eee8;"
            "letter-spacing:-0.01em;margin-bottom:4px"));
        val desc = doc.call<val>("createElement", std::string("div"));
        desc.set("textContent", std::string("Rewrite saves onto your current WAYD instead of creating a new one"));
        desc["style"].set("cssText", std::string(
            "font-family:" + sans + ";font-size:11px;color:#5a5570;line-height:1.55"));
        copy.call<void>("appendChild", label);
        copy.call<void>("appendChild", desc);
        val sw = doc.call<val>("createElement", std::string("div"));
        sw.set("id", std::string("apex-menu-switch"));
        sw["style"].set("cssText", std::string(
            "position:relative;flex-shrink:0;width:34px;height:18px;border-radius:9px;"
            "backdrop-filter:blur(8px) saturate(140%);-webkit-backdrop-filter:blur(8px) saturate(140%);"
            "box-sizing:border-box;margin-top:1px;cursor:pointer;"
            "transition:background 0.2s,border-color 0.2s,box-shadow 0.2s;"
            "background:" + std::string(on ? "rgba(245,158,11,0.08)" : "rgba(255,255,255,0.06)") +
            ";border:1px solid " + std::string(on ? "rgba(245,158,11,0.22)" : "rgba(255,255,255,0.14)") +
            ";box-shadow:" + std::string(on
                ? "inset 0 1px 0 rgba(255,255,255,0.12),inset 0 -1px 0 rgba(0,0,0,0.15),0 0 12px rgba(245,158,11,0.14)"
                : "inset 0 1px 0 rgba(255,255,255,0.08),inset 0 -1px 0 rgba(0,0,0,0.20)")));
        val knob = doc.call<val>("createElement", std::string("div"));
        knob.set("id", std::string("apex-menu-knob"));
        knob["style"].set("cssText", std::string(
            "position:absolute;top:2px;width:12px;height:12px;border-radius:50%;"
            "transition:left 0.2s,background 0.2s,box-shadow 0.2s;"
            "left:" + std::string(on ? "16px" : "2px") +
            ";background:" + std::string(on ? "#f59e0b" : "rgba(255,255,255,0.55)") +
            ";box-shadow:" + std::string(on
                ? "0 1px 3px rgba(0,0,0,0.5),0 0 8px rgba(245,158,11,0.14),inset 0 1px 0 rgba(255,255,255,0.3)"
                : "0 1px 3px rgba(0,0,0,0.4),inset 0 1px 0 rgba(255,255,255,0.2)")));
        sw.call<void>("appendChild", knob);
        bodyRow.call<void>("appendChild", copy);
        bodyRow.call<void>("appendChild", sw);
        scroll.call<void>("appendChild", bodyRow);

        val quests = doc.call<val>("createElement", std::string("div"));
        quests.set("id", std::string("apex-menu-quests"));
        quests["style"].set("cssText", std::string(
            "display:flex;flex-direction:column;padding:16px 0;"
            "border-bottom:1px solid rgba(255,255,255,0.06);box-sizing:border-box"));
        val qTitleBlock = doc.call<val>("createElement", std::string("div"));
        qTitleBlock["style"].set("cssText", std::string(
            "display:flex;align-items:flex-start;justify-content:space-between;gap:8px;margin-bottom:11px"));
        val qLeft = doc.call<val>("createElement", std::string("div"));
        qLeft["style"].set("cssText", std::string("flex:1;min-width:0"));
        val qTitle = doc.call<val>("createElement", std::string("div"));
        qTitle.set("textContent", std::string("Daily Quests"));
        qTitle["style"].set("cssText", std::string(
            "font-family:" + sans + ";font-size:12px;font-weight:600;color:#f0eee8;"
            "margin-bottom:4px;letter-spacing:-0.01em"));
        val qDesc = doc.call<val>("createElement", std::string("div"));
        qDesc.set("textContent", std::string("Automatically complete all daily quests including gifts, pet interactions, and challenges. Works for both VIP and non-VIP accounts."));
        qDesc["style"].set("cssText", std::string(
            "font-family:" + sans + ";font-size:11px;color:#5a5570;line-height:1.55"));
        qLeft.call<void>("appendChild", qTitle);
        qLeft.call<void>("appendChild", qDesc);
        val qBadge = doc.call<val>("createElement", std::string("span"));
        qBadge.set("id", std::string("apex-menu-quest-status"));
        qBadge.set("textContent", std::string("0 done"));
        qBadge["style"].set("cssText", std::string(
            "font-family:" + mono + ";font-size:10px;font-weight:500;color:#f59e0b;"
            "background:rgba(245,158,11,0.08);border:1px solid rgba(245,158,11,0.22);"
            "border-radius:4px;padding:2px 7px;white-space:nowrap;flex-shrink:0;margin-top:1px;letter-spacing:0.03em"));
        qTitleBlock.call<void>("appendChild", qLeft);
        qTitleBlock.call<void>("appendChild", qBadge);
        quests.call<void>("appendChild", qTitleBlock);
        val qControls = doc.call<val>("createElement", std::string("div"));
        qControls["style"].set("cssText", std::string("display:flex;align-items:stretch;gap:8px"));
        val qbtn = makeApexButton("apex-menu-quest-btn", "Run All Quests", false, "apex-menu-quest-label");
        qbtn.call<void>("addEventListener", std::string("click"), val::module_property("onQuestsClick"));
        val sel = doc.call<val>("createElement", std::string("select"));
        sel.set("id", std::string("apex-menu-speed"));
        sel["style"].set("cssText", std::string(
            "flex:none;width:118px;padding:8px 28px 8px 10px;box-sizing:border-box;"
            "background-color:rgba(255,255,255,0.03);border:1px solid rgba(255,255,255,0.06);"
            "border-radius:6px;color:#f0eee8;font-family:" + sans +
            ";font-size:12px;outline:none;cursor:pointer;appearance:none;-webkit-appearance:none;color-scheme:dark;"
            "background-image:url(\"data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' width='10' height='6'%3E%3Cpath d='M1 1l4 4 4-4' stroke='%235a5570' stroke-width='1.5' fill='none'/%3E%3C/svg%3E\");"
            "background-repeat:no-repeat;background-position:right 10px center"));
        const char* speedVals[5] = {"2", "1.5", "1", "0.5", "0.25"};
        const char* speedLabels[5] = {"Very Slow", "Slow", "Normal", "Fast", "Very Fast"};
        for (int i = 0; i < 5; ++i) {
            val opt = doc.call<val>("createElement", std::string("option"));
            opt.set("value", std::string(speedVals[i]));
            opt.set("textContent", std::string(speedLabels[i]));
            sel.call<void>("appendChild", opt);
        }
        {
            std::string sp = lsGet("ugcQuestSpeed");
            bool speedOk = false;
            for (int i = 0; i < 5; ++i) if (sp == speedVals[i]) speedOk = true;
            sel.set("value", std::string(speedOk ? sp : "1"));
        }
        sel.call<void>("addEventListener", std::string("change"), val::module_property("onQuestSpeedChange"));
        qControls.call<void>("appendChild", qbtn);
        qControls.call<void>("appendChild", sel);
        quests.call<void>("appendChild", qControls);
        scroll.call<void>("appendChild", quests);

        val statusWrap = doc.call<val>("createElement", std::string("div"));
        statusWrap.set("id", std::string("apex-menu-status-wrap"));
        statusWrap["style"].set("cssText", std::string(
            "display:flex;flex-direction:column;padding:16px 0 20px;box-sizing:border-box"));
        val sTitleBlock = doc.call<val>("createElement", std::string("div"));
        sTitleBlock["style"].set("cssText", std::string("margin-bottom:11px"));
        val sTitle = doc.call<val>("createElement", std::string("div"));
        sTitle.set("textContent", std::string("Status"));
        sTitle["style"].set("cssText", std::string(
            "font-family:" + sans + ";font-size:12px;font-weight:600;color:#f0eee8;"
            "margin-bottom:4px;letter-spacing:-0.01em"));
        val sDesc = doc.call<val>("createElement", std::string("div"));
        sDesc.set("textContent", std::string("Update your \"What Are You Doing\" message without losing Loveits or Comments. Keeps your social engagement history intact."));
        sDesc["style"].set("cssText", std::string(
            "font-family:" + sans + ";font-size:11px;color:#5a5570;line-height:1.55"));
        sTitleBlock.call<void>("appendChild", sTitle);
        sTitleBlock.call<void>("appendChild", sDesc);
        statusWrap.call<void>("appendChild", sTitleBlock);
        val sinput = doc.call<val>("createElement", std::string("input"));
        sinput.set("id", std::string("apex-menu-status-input"));
        sinput.set("type", std::string("text"));
        sinput.set("placeholder", std::string("What are you doing?"));
        sinput.set("maxLength", val(100));
        sinput["style"].set("cssText", std::string(
            "display:block;width:100%;padding:8px 10px;box-sizing:border-box;margin-bottom:8px;"
            "background:rgba(255,255,255,0.03);border:1px solid rgba(255,255,255,0.06);"
            "border-radius:6px;color:#f0eee8;font-family:" + sans +
            ";font-size:12px;outline:none;transition:border-color 0.15s,box-shadow 0.15s"));
        statusWrap.call<void>("appendChild", sinput);
        val srow = doc.call<val>("createElement", std::string("div"));
        srow["style"].set("cssText", std::string("display:flex;align-items:center;gap:8px;width:100%"));
        val sbtn = makeApexButton("apex-menu-status-btn", "Update Status", false, "");
        sbtn.call<void>("addEventListener", std::string("click"), val::module_property("onStatusSetClick"));
        val rbtn = makeApexButton("apex-menu-restore-btn", "Restore Status", false, "");
        rbtn.call<void>("addEventListener", std::string("click"), val::module_property("onRestoreClick"));
        srow.call<void>("appendChild", sbtn);
        srow.call<void>("appendChild", rbtn);
        statusWrap.call<void>("appendChild", srow);
        val smsg = doc.call<val>("createElement", std::string("span"));
        smsg.set("id", std::string("apex-menu-status-msg"));
        smsg["style"].set("cssText", std::string(
            "display:block;font-family:" + sans + ";font-size:11px;color:#5a5570;"
            "min-height:14px;line-height:1.55;margin-top:8px"));
        statusWrap.call<void>("appendChild", smsg);
        val rlist = doc.call<val>("createElement", std::string("div"));
        rlist.set("id", std::string("apex-menu-restore-list"));
        rlist["style"].set("cssText", std::string(
            "display:none;flex-direction:column;max-height:208px;overflow-y:auto;"
            "padding-right:4px;box-sizing:border-box;margin-top:6px"));
        statusWrap.call<void>("appendChild", rlist);
        scroll.call<void>("appendChild", statusWrap);

        val bubble = doc.call<val>("createElement", std::string("div"));
        bubble.set("id", std::string("apex-menu-bubble"));
        bubble.set("title", std::string("APEX"));
        bubble.set("textContent", std::string("A"));
        bubble["style"].set("cssText", std::string(
            "position:fixed;top:12px;left:12px;z-index:2147483647;"
            "width:38px;height:38px;border-radius:50%;display:none;"
            "align-items:center;justify-content:center;cursor:pointer;touch-action:none;"
            "background:#080810;border:1px solid rgba(245,158,11,0.35);color:#f59e0b;"
            "font-family:'Inter',-apple-system,BlinkMacSystemFont,'Segoe UI',Roboto,Helvetica,Arial,sans-serif;"
            "font-size:14px;font-weight:700;letter-spacing:0.06em;user-select:none;"
            "box-shadow:0 0 20px rgba(245,158,11,0.14),0 8px 24px rgba(0,0,0,0.5)"));
        bubble.call<void>("addEventListener", std::string("click"), val::module_property("onMenuBubbleClick"));
        bubble.call<void>("addEventListener", std::string("pointerdown"), val::module_property("onMenuPointerDown"));
        bubble.call<void>("addEventListener", std::string("pointermove"), val::module_property("onMenuPointerMove"));
        bubble.call<void>("addEventListener", std::string("pointerup"), val::module_property("onMenuPointerUp"));
        root.call<void>("appendChild", panel);
        root.call<void>("appendChild", bubble);
        try {
            val w = val::global("window");
            if (w["_apexMenuWindowHooks"].isUndefined()) {
                w.call<void>("addEventListener", std::string("pointermove"), val::module_property("onMenuPointerMove"));
                w.call<void>("addEventListener", std::string("pointerup"), val::module_property("onMenuPointerUp"));
                w.set("_apexMenuWindowHooks", val(true));
            }
        } catch (...) {}
    } catch (...) {}
}

void onMenuReady() {
    createMenu();
}

}
