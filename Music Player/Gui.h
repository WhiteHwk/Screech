#pragma once
// Gui.h - opens the player window. All the drawing lives in GuiUi.cpp.

#include <vector>

#include "GuiUi.h"   // FolderHandler
class AudioPlayer;
class Playlist;
struct Album;

// Opens the window and runs until it is closed. Returns 0 on success.
// `albums` is optional; if given it must stay alive (and be kept up to date) while the window is open.
// `onFolder` is optional; it is called after the user picks a folder from the three-dot menu (see GuiUi.h).
int runGui(AudioPlayer& player, Playlist& playlist, const std::vector<Album>* albums = nullptr, FolderHandler onFolder = nullptr);