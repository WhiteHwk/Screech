#pragma once
// Album.h - what the front end needs to know about an album.
// The back end (Library) builds a std::vector<Album>; the window only reads it.

#include <string>
#include <vector>

struct Album
{
	std::string title;           // album name ("" = unknown)
	std::string artist;          // album artist ("" = unknown / various artists)
	int year = 0;                // 0 = unknown
	std::vector<int> trackIds;   // indexes into the Playlist (what Playlist::at(i) takes), in play order
};