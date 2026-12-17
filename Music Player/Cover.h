#pragma once
// Cover.h - reads the album art that is stored inside an audio file's tags.

#include <cstddef>
#include <filesystem>
#include <vector>

struct CoverPixels
{
	int width = 0;
	int height = 0;
	std::vector<unsigned char> rgba;   // width * height * 4 bytes, 8 bits per channel
	unsigned char avgR = 0, avgG = 0, avgB = 0;   // average colour of the picture
};

// Looks for embedded artwork in the file (MP3 / FLAC / M4A / OGG ...), decodes it
// (JPEG, PNG, BMP, ...) and shrinks it so neither side is much bigger than maxSize.
// Returns false if the file has no picture or it can't be decoded.
// Safe to call from a background thread.
bool loadCoverPixels(const std::filesystem::path& file, int maxSize, CoverPixels& out);

// The same decoding and shrinking for a picture that is already in memory (a PNG / JPEG file's bytes).
bool decodeImageBytes(const unsigned char* data, size_t size, int maxSize, CoverPixels& out);