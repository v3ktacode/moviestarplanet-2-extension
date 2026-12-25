#pragma once

#include <string>

#include <emscripten/emscripten.h>
#include <emscripten/val.h>

namespace apex {

void onQuestsClick(emscripten::val event);
void onHttpDone(int status, const std::string& text);
void onSleepDone();

}

extern "C" void apex_js_http(emscripten::EM_VAL method, emscripten::EM_VAL url,
                                emscripten::EM_VAL body, emscripten::EM_VAL auth,
                                emscripten::EM_VAL extraName, emscripten::EM_VAL extraValue);
extern "C" void apex_js_sleep(int ms);
