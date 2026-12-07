#include "Library.h"
#include "Metadata.h"
namespace fs = std::filesystem;

int scanFolder(const std::string& directoryPath, Playlist& playlist)
{
	int count = 0;
	try
	{
		std::set<std::string> supportedExt = { ".mp3", ".wav", ".flac" };
		if (!fs::is_directory(directoryPath)) return -1;
		for (const auto& entry : fs::directory_iterator(directoryPath))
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