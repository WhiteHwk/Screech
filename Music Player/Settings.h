#pragma once
#include <fstream>
#include <algorithm>
#include <cstdlib>
#include <string>
#include <filesystem>
#include <shlobj.h>
#include <knownfolders.h>

struct Settings 
{
	std::filesystem::path lastFolder;
	float volume = 0.8f;
	bool dark = false;
	bool trayMode = 1;
};

static std::filesystem::path settingsFile();
Settings loadSettings();
void saveSettings(const Settings& s);
std::filesystem::path defaultMusicFolder();