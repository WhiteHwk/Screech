#pragma once

#include "Track.h"

bool readMetadata(Track& track);
std::string readLyrics(const std::filesystem::path& file);