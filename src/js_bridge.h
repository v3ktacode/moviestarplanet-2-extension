#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include <emscripten/emscripten.h>
#include <emscripten/val.h>

namespace apex {

void processBuffer(emscripten::val buffer, const std::string& url);

std::vector<uint8_t> valToBytes(emscripten::val buffer);

int apex_alloc(int len);

void apex_process_ptr(int ptr, int len, const std::string& url);

}

extern "C" void apex_handle_fetch_response(emscripten::EM_VAL responseVal,
                                                emscripten::EM_VAL urlVal);

extern "C" void apex_handle_text_response(emscripten::EM_VAL responseVal,
                                                emscripten::EM_VAL urlVal);

extern "C" void apex_fetch_with_rewrite(emscripten::EM_VAL target,
                                               emscripten::EM_VAL thisArg,
                                               emscripten::EM_VAL args,
                                               emscripten::EM_VAL url,
                                               emscripten::EM_VAL waydId);
