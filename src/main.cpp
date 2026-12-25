#include <emscripten/bind.h>
#include <emscripten/val.h>

#include "hooks.h"
#include "js_bridge.h"
#include "menu.h"
#include "quests.h"
#include "session.h"
#include "status.h"

using emscripten::val;

EMSCRIPTEN_BINDINGS(extension) {
    emscripten::function("onFetch", &apex::onFetch);
    emscripten::function("onFetchResponse", &apex::onFetchResponse);
    emscripten::function("onArrayBuffer", &apex::onArrayBuffer);
    emscripten::function("onBody", &apex::onBody);
    emscripten::function("onFetchError", &apex::onFetchError);
    emscripten::function("onOpen", &apex::onOpen);
    emscripten::function("onSend", &apex::onSend);
    emscripten::function("onLoadEnd", &apex::onLoadEnd);
    emscripten::function("processBuffer", &apex::processBuffer);

    emscripten::function("onSetRequestHeader", &apex::onSetRequestHeader);
    emscripten::function("apex_on_response_text", &apex::onResponseText);
    emscripten::function("apex_is_wayd_bson", &apex::apexIsWaydBson);
    emscripten::function("onMenuToggle", &apex::onMenuToggle);
    emscripten::function("onQuestsClick", &apex::onQuestsClick);
    emscripten::function("apex_on_http_done", &apex::onHttpDone);
    emscripten::function("apex_on_sleep_done", &apex::onSleepDone);
    emscripten::function("onQuestSpeedChange", &apex::onQuestSpeedChange);
    emscripten::function("onStatusSetClick", &apex::onStatusSetClick);
    emscripten::function("onRestoreClick", &apex::onRestoreClick);
    emscripten::function("onRestoreEntryClick", &apex::onRestoreEntryClick);
    emscripten::function("apex_on_status_http_done", &apex::onStatusHttpDone);
    emscripten::function("apex_on_status_bytes_done", &apex::onStatusBytesDone);
    emscripten::function("onMenuReady", &apex::onMenuReady);
    emscripten::function("onMenuMinimize", &apex::onMenuMinimize);
    emscripten::function("onMenuClose", &apex::onMenuClose);
    emscripten::function("onMenuBubbleClick", &apex::onMenuBubbleClick);
    emscripten::function("onMenuPointerDown", &apex::onMenuPointerDown);
    emscripten::function("onMenuPointerMove", &apex::onMenuPointerMove);
    emscripten::function("onMenuPointerUp", &apex::onMenuPointerUp);
    emscripten::function("apex_alloc", &apex::apex_alloc);
    emscripten::function("apex_process_ptr", &apex::apex_process_ptr);
}

int main() {
    val window = val::global("window");
    val xhrProto = val::global("XMLHttpRequest")["prototype"];

    auto hook = [](val object, const char* name, const char* handlerName) {
        val handler = val::object();
        handler.set("apply", val::module_property(handlerName));
        object.set(name, val::global("Proxy").new_(object[name], handler));
    };
    hook(window, "fetch", "onFetch");
    hook(xhrProto, "open", "onOpen");
    hook(xhrProto, "send", "onSend");
    hook(xhrProto, "setRequestHeader", "onSetRequestHeader");
    apex::createMenu();

    return 0;
}
