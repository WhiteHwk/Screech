#include <sstream>
#include <vector>
#include <cstdlib>
#include <fstream>
#include <filesystem>
#include "Cache.h"

static std::filesystem::path cacheFile()
{
	char* buf = nullptr;
	size_t len = 0;
	_dupenv_s(&buf, &len, "APPDATA");
	if (!buf) return "";
	std::filesystem::path file = std::filesystem::path(buf) / "MusicPlayer" / "library.cache";
	free(buf);
	return file;
}

static std::string clean(std::string s)
{
	for (char& c : s)
		if (c == '\t' || c == '\n' || c == '\r') c = ' ';
	return s;
}

static std::vector<std::string> splitTabs(const std::string& line)
{
	std::vector<std::string> parts;
	std::istringstream in(line);
	std::string piece;
	while (std::getline(in, piece, '\t')) parts.push_back(piece);
	return parts;
}

void saveCache(const TrackCache& cache)
{
	auto file = cacheFile();
	if (file.empty()) return;
	std::error_code ec;
	std::filesystem::create_directories(file.parent_path(), ec);
	std::ofstream out(file);
	if (!out) return;
	out << "SCREECH-CACHE 1" << "\n";
	for (const auto& [key,e]:cache)
	{
		out << key << "\t";
		out << e.size << "\t";
		out << e.stamp << "\t";
		out << clean(e.track.title) << "\t";
		out << clean(e.track.artist) << "\t";
		out << clean(e.track.album) << "\t";
		out << clean(e.track.albumArtist) << "\t";
		out << e.track.duration << "\t";
		out << e.track.trackNumber << "\t";
		out << e.track.discNumber << "\t";
		out << e.track.year << "\n";
	}
}

TrackCache loadCache()
{
	TrackCache tc;
	std::string line;
	auto file = cacheFile();
	if (file.empty()) return tc;
	std::ifstream in(file);
	if (!in) return tc;
	std::string header;
	std::getline(in, header);
	if (header != "SCREECH-CACHE 1") return tc;
	while (std::getline(in, line))
	{
		CacheEntry ce;
		auto c = splitTabs(line);
		if (c.size() != 11) continue;
		try
		{
			ce.size = std::stoull(c[1]);
			ce.stamp = std::stoull(c[2]);
			ce.track.title = c[3];
			ce.track.artist = c[4];
			ce.track.album = c[5];
			ce.track.albumArtist = c[6];
			ce.track.duration = std::stof(c[7]);
			ce.track.trackNumber = std::stoi(c[8]);
			ce.track.discNumber = std::stoi(c[9]);
			ce.track.year = std::stoi(c[10]);
		}
		catch (...) { continue; }
		tc[c[0]] = ce;
	}
	return tc;
}