#include "Cache.h"
#include "Library.h"
#include "Metadata.h"
namespace fs = std::filesystem;

int scanFolder(const std::filesystem::path& directoryPath, Playlist& playlist, std::atomic<int>* done,std::atomic<bool>* cancel)
{
	int count = 0;
	TrackCache oldCache = loadCache();
	TrackCache newCache;
	try
	{
		std::set<std::string> supportedExt = { ".mp3", ".wav", ".flac" };
		if (!fs::is_directory(directoryPath)) return -1;
		for (const auto& entry : fs::recursive_directory_iterator(directoryPath,fs::directory_options::skip_permission_denied))
		{
			if (cancel && cancel->load()) return -1;
			if (!entry.is_regular_file()) continue;
			std::string ext = entry.path().extension().string();
			std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(tolower(c)); });
			if (!supportedExt.contains(ext)) continue;

			auto u = entry.path().u8string();
			std::string key(u.begin(), u.end());           // not .string(): it can mangle non-English names

			std::error_code ec1, ec2;
			auto size = fs::file_size(entry.path(), ec1);
			long long stamp = fs::last_write_time(entry.path(), ec2).time_since_epoch().count();
			bool usable = !ec1 && !ec2;                    // if Windows could not tell us, read the file the normal way

			Track t;
			auto hit = usable ? oldCache.find(key) : oldCache.end();

			if (hit != oldCache.end() && hit->second.size == size && hit->second.stamp == stamp)
			{
				t = hit->second.track;          // same file as last time: reuse its tags
				t.filePath = entry.path();      // the path isn't stored in the cache's track data, so set it again
			}
			else
			{
				t.filePath = entry.path();
				auto stemU = entry.path().stem().u8string();
				t.title = std::string(stemU.begin(), stemU.end());
				try { readMetadata(t); }
				catch (...) {}
			}

			playlist.add(t);
			if (usable) newCache[key] = CacheEntry{ size, stamp, t };
			count++;
			if (done) done->store(count);
		}
		if (count > 0) saveCache(newCache);
		if (count == 0) return count;
	}
	catch (...)
	{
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
			a.title = t->album.empty() ? "Unknown Album" : t->album;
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

void LibraryLoader::start(const std::filesystem::path& directoryPath)
{
	if (worker_.joinable())
	{
		cancel_ = true;
		worker_.join();
	}
	cancel_ = false;
	done_ = 0;
	finished_ = false;

	worker_ = std::thread([this, directoryPath]()
	{
		Playlist local;
		int n = scanFolder(directoryPath, local, &done_, &cancel_);
		fresh_ = std::move(local);
		count_ = n;
		finished_ = true;
	});
}

bool LibraryLoader::finished() const
{
	return finished_;
}

int LibraryLoader::scanned() const
{
	return done_;
}

int LibraryLoader::result(Playlist& out)
{
	if (!finished_) return -2;
	if (worker_.joinable())
	{
		worker_.join();
	}
	out = std::move(fresh_);
	finished_ = false;
	return count_;
}

LibraryLoader::~LibraryLoader()
{
	cancel_ = true;
	if (worker_.joinable())
	{
		worker_.join();
	}
}

std::vector<int> searchTracks(const Playlist& playlist, const std::string& query)
{
	std::vector<int> match;
	std::string q = toLower(query);
	std::istringstream in(q);
	std::string word;
	std::vector<std::string> words;
	while (in >> word) words.push_back(word);
	if (words.empty()) return match;

	for (int i = 0;i < playlist.size();i++)
	{
		const Track* t = playlist.at(i);
		if (!t) continue;

		std::string songMatch = toLower(t->title + " " + t->artist + " " + t->album);

		bool allFound = true;
		for (const std::string& w : words)
		{
			if (songMatch.find(w) == std::string::npos)
			{
				allFound = false;
				break;
			}
		}
		if (allFound) match.push_back(i);
	}
	return match;
}