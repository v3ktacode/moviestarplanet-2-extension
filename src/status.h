#pragma once

#include <string>

#include <emscripten/val.h>

namespace apex {

void onStatusSetClick(emscripten::val event);
void onRestoreClick(emscripten::val event);
void onRestoreEntryClick(emscripten::val event);
void onStatusHttpDone(int status, const std::string& text);
void onStatusBytesDone(int status, emscripten::val buffer);

}
