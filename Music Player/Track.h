#pragma once
#include <string>
#include <filesystem>

struct Track
{
	std::filesystem::path filePath;
	std::string title;
	std::string artist;
	std::string album;
	float duration = 0.0f;
	std::string albumArtist;
	int trackNumber = 0;
	int discNumber = 0;
	int year = 0;
};