// Music Player.h : Include file for standard system include files,
// or project specific include files.

#pragma once

#include <iostream>
#include <cctype>
#include <set>
#include <conio.h>
#include <thread>
#include <chrono>
#include <limits>
#include <filesystem>
#include "AudioPlayer.h"
#include "Playlist.h"
#include "Library.h"
#include "Gui.h"
#include "Settings.h"
#include "Metadata.h"

bool startPlayingSong(AudioPlayer& player, const Playlist& playlist);