#pragma once
// Gui.h - opens the player window. All the drawing lives in GuiUi.cpp.

#include <filesystem>
#include <vector>

#include "GuiUi.h"   // FolderLoader
class AudioPlayer;
class Playlist;
struct Album;

// Things the window remembers between runs. Pass it to runGui: the window starts with these values
// and writes the final ones back into it when it closes.
struct GuiSettings
{
	bool dark = false;      // dark theme?
	float volume = 0.8f;    // 0 .. 1
	int trayMode = 1;       // 0 = the close button quits, 1 = the close button hides the window to the tray
};

// Opens the window and runs until it is closed. Returns 0 on success.
// `albums` is optional; if given it must stay alive (and be kept up to date) while the window is open.
// `loader` is optional; it loads the folder the user picks from the three-dot menu in the background (see GuiUi.h).
int runGui(AudioPlayer& player, Playlist& playlist, const std::vector<Album>* albums = nullptr, FolderLoader loader = {},
	GuiSettings* settings = nullptr,    // optional: starting theme/volume in, final theme/volume out
	const std::filesystem::path& initialFolder = {},   // optional: load this folder right after the window opens
	SearchFn search = {},                              // optional: turns on the search box (see GuiUi.h)
	LyricsFn lyrics = {});                            // optional: turns on the lyrics panel (see GuiUi.h)