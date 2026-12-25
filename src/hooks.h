#pragma once

#include <emscripten/val.h>

namespace apex {

emscripten::val onFetch(emscripten::val target, emscripten::val thisArg, emscripten::val args);
void onFetchResponse(emscripten::val response);
void onArrayBuffer(emscripten::val buffer);
void onBody(emscripten::val body);
void onFetchError(emscripten::val error);
emscripten::val onOpen(emscripten::val target, emscripten::val xhr, emscripten::val args);
void onLoadEnd(emscripten::val event);
emscripten::val onSend(emscripten::val target, emscripten::val xhr, emscripten::val args);
bool apexIsWaydBson(emscripten::val buffer);
emscripten::val onSetRequestHeader(emscripten::val target, emscripten::val thisArg, emscripten::val args);

}
