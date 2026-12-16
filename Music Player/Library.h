#pragma once

#include <filesystem>
#include <string>
#include <set>
#include <iostream>
#include <algorithm>
#include <cctype>
#include <map>
#include <vector>
#include <thread>
#include <sstream>
#include <atomic>
#include "Playlist.h"
#include "Album.h"

class LibraryLoader
{
private:
	std::thread worker_;
	std::atomic<int> done_{ 0 };
	std::atomic<bool> cancel_{ false };
	std::atomic<bool> finished_{ false };
	Playlist fresh_;       // only the worker writes this, and only until finished_ is true
	int count_ = 0;        // the scan result (-1 on failure)
public:
	~LibraryLoader();
	void start(const std::filesystem::path&);
	bool finished() const;
	int scanned() const;
	int result(Playlist& out);
};

int scanFolder(const std::filesystem::path& directoryPath, Playlist& playlist, std::atomic<int>* done = nullptr, std::atomic<bool>* cancel = nullptr);
std::vector < Album> buildAlbums(const Playlist& playlist);
std::vector<int> searchTracks(const Playlist& playlist, const std::string& query);