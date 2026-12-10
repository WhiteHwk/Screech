#pragma once

#include <filesystem>
#include <string>
#include <set>
#include <iostream>
#include <algorithm>
#include <cctype>
#include <map>
#include "Playlist.h"
#include "Album.h"

int scanFolder(const std::filesystem::path& directoryPath, Playlist& playlist);
static std::string toLower(std::string s);
std::vector < Album> buildAlbums(const Playlist& playlist);