#include "Library.h"
#include "Metadata.h"
namespace fs = std::filesystem;

int scanFolder(const std::filesystem::path& directoryPath, Playlist& playlist)
{
	int count = 0;
	try
	{
		std::set<std::string> supportedExt = { ".mp3", ".wav", ".flac" };
		if (!fs::is_directory(directoryPath)) return -1;
		for (const auto& entry : fs::recursive_directory_iterator(directoryPath))
		{
			if (!entry.is_regular_file()) continue;
			std::string ext = entry.path().extension().string();
			std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(tolower(c)); });
			if (!supportedExt.contains(ext)) continue;

			Track t;
			t.filePath = entry.path();
			auto u = entry.path().stem().u8string();
			t.title = std::string(u.begin(), u.end());
			readMetadata(t);
			playlist.add(t);
			count++;
		}
		if (count == 0)
		{
			std::cout << "No songs found in the directory." << std::endl;
			return count;
		}
	}
	catch (const fs::filesystem_error& e)
	{
		std::cout << "Error occurred while scanning folder: " << e.what() << std::endl;
		return -1;
	}
	
	playlist.sortByName();
	return count;
}

static std::string toLower(std::string s)
{
	std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
	return s;
}

std::vector<Album> buildAlbums(const Playlist& playlist)
{
	std::vector<Album> albums;
	std::map<std::string, int> albumMap;
	for (auto i = 0;i < playlist.size();i++)
	{
		const Track* t = playlist.at(i);
		if (!t) continue;
		std::string albumKey;
		if (!t->albumArtist.empty())
		{
			albumKey = toLower(t->album) + "|" + toLower(t->albumArtist);
		}
		else albumKey = toLower(t->album);

		if (albumMap.find(albumKey) == albumMap.end())
		{
			Album a;
			a.title = t->album;
			a.artist = t->albumArtist;
			a.year = t->year;
			albums.push_back(a);
			albumMap[albumKey] = static_cast<int>(albums.size() - 1);
		}
		int index = albumMap[albumKey];
		albums[index].trackIds.push_back(i);
		if (albums[index].year == 0) albums[index].year = t->year;
	}
	for (Album& a : albums)
	{
		if (!a.artist.empty() || a.trackIds.empty()) continue;
		const Track* first = playlist.at(a.trackIds[0]);
		bool same = (first != nullptr);
		for (int id : a.trackIds)
		{
			const Track* st = playlist.at(id);
			if (st && first && st->artist != first->artist) { same = false; break; }
		}
		a.artist = same ? first->artist : "Various Artists";
	}
	for (Album& a : albums)
	{
		std::stable_sort(a.trackIds.begin(), a.trackIds.end(), [&](int x, int y)
			{
				const Track* tx = playlist.at(x);
				const Track* ty = playlist.at(y);
				if (!tx || !ty) return false;
				if (tx->discNumber != ty->discNumber) return tx->discNumber < ty->discNumber;
				if (tx->trackNumber != ty->trackNumber) return tx->trackNumber < ty->trackNumber;
				return tx->title < ty->title;
			});
	}
	std::sort(albums.begin(), albums.end(), [](const Album& a, const Album& b)
		{return toLower(a.title) < toLower(b.title);});
	
	return albums;
}