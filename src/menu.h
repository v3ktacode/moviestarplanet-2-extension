#pragma once

#include <string>
#include <vector>

#include <emscripten/val.h>

namespace apex {

struct StatusEntry {
    std::string id;
    std::string text;
    std::string date;
    long long loveit = 0;
};

void createMenu();
void onMenuToggle(emscripten::val event);
void onMenuMinimize(emscripten::val event);
void onMenuClose(emscripten::val event);
void onMenuBubbleClick(emscripten::val event);
void onMenuPointerDown(emscripten::val event);
void onMenuPointerMove(emscripten::val event);
void onMenuPointerUp(emscripten::val event);
void setQuestStatus(const std::string& text);
void setQuestRunning(bool running);
void onQuestSpeedChange(emscripten::val event);
void setStatusMessage(const std::string& text);
void setStatusBusy(bool busy);
void clearStatusInput();
void showRestoreLoading();
void showRestoreList(const std::vector<StatusEntry>& entries);
void onMenuReady();

}
