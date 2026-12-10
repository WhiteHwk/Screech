#pragma once

#include <vector>
#include <string>
#include <algorithm>
#include "Track.h"

class Playlist
{
private:
	std::vector<Track> tracks;
	int currentTrack = -1;
public:
	Playlist() = default;
	~Playlist() = default;

	const Track* current() const;
	const Track* at(int index) const;                       
	int currentIndex() const { return currentTrack; }
	void add(const Track& track);
	void remove(int index);
	bool next();
	bool previous();
	void select(int index);
	int size() const;
	void sortByName();
	bool endOfPlaylist() const;
};