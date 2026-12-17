#pragma once
#include <map>
#include <string>

// Shared between the updater (main.cpp) and the mod list screen
std::map<std::string, std::string> targets(); // id -> repo
std::string displayName(std::string const& id);
std::string statusOf(std::string const& id);
void checkOne(std::string const& id);
void installUpdate(std::string const& id);
bool isLinked(std::string const& id);
void removeLinked(std::string const& id);
std::string currentDownload();
int downloadPercent();
void cancelCurrentDownload();
void openDownloadPopup();
void openModList();
