#pragma once

#include <string>

#include <emscripten/val.h>

namespace apex {

bool isTokenEndpoint(const std::string& url);
bool isGraphqlEndpoint(const std::string& url);
bool isContentEndpoint(const std::string& url);

void handleTokenJson(const std::string& json);
void handleTokenValue(const std::string& idToken);
void handleGraphqlJson(const std::string& json);
void handleGraphqlObject(emscripten::val ugc);
void onResponseText(const std::string& text, const std::string& url);


bool waydEditEnabled();
void setWaydEditEnabled(bool on);

std::string sessionAccessToken();
std::string sessionApiBase();
void sessionCaptureBearer(const std::string& authHeader);
void sessionCaptureBase(const std::string& url);

std::string sessionProfileId();
std::string sessionWaydId();

}
