#pragma once

#include <filesystem>
#include <string>
#include <set>
#include <iostream>
#include <algorithm>
#include <cctype>
#include "Playlist.h"

int scanFolder(const std::string& directoryPath, Playlist& playlist);