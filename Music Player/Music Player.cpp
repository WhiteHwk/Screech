// Music Player.cpp : Defines the entry point for the application.
//
#define NOMINMAX
#include <filesystem>
#include <vector>
#include <windows.h>
#include <cstdio>
#include "Music Player.h"

using namespace std;
namespace fs = std::filesystem;

static std::string formatTime(float seconds)
{
	int total = static_cast<int>(seconds + 0.5f);
	char buf[16];
	std::snprintf(buf, sizeof buf, "%d:%02d", total / 60, total % 60);
	return buf;
}

bool startPlayingSong(AudioPlayer& player, const Playlist& playlist)
{
	const Track* curr = playlist.current();
	if (!curr)
	{
		cout << "No track selected." << endl;
		return false;
	}
	if (!player.load(curr->filePath))
	{
		cout << "Could not load. " << curr->filePath.filename().string() << endl;
		return false;
	}

	cout << "Length: " << formatTime(curr->duration) << " minutes" << endl;
	cout << "Now playing: " << curr->title << " by " << curr->artist << " from the album " << curr->album << endl;
	player.play();
	return true;
}

int main(int argc, char** argv)
{
	AudioPlayer player;
	Playlist playlist;
	char ch;
	float pos = 0;
	Settings settings = loadSettings();
	player.setVolume(settings.volume);

	std::filesystem::path startFolder = defaultMusicFolder();
	if (!settings.lastFolder.empty() && std::filesystem::is_directory(settings.lastFolder))
		startFolder = settings.lastFolder;

	bool useConsole = (argc > 1 && string(argv[1]) == "--console");
	std::vector<Album> albums;

	if (useConsole)
	{
		if (AttachConsole(ATTACH_PARENT_PROCESS) || AllocConsole())
		{
			FILE* f = nullptr;
			freopen_s(&f, "CONOUT$", "w", stdout);
			freopen_s(&f, "CONOUT$", "w", stderr);
			freopen_s(&f, "CONIN$", "r", stdin);
		}
		int songCount = scanFolder(startFolder, playlist);
		if (songCount <= 0)
		{
			cout << "No songs found in the directory." << endl;
			return -1;
		}
		albums = buildAlbums(playlist);
	}

	LibraryLoader loader;
	std::filesystem::path pendingFolder;

	FolderLoader folderLoader;

	folderLoader.start = [&](const std::filesystem::path& folder)
	{
		pendingFolder = folder;
		loader.start(folder);
	};

	folderLoader.poll = [&](int& scanned) -> int
	{
		if (!loader.finished())
		{
			scanned = loader.scanned();
			return -2;
		}
		Playlist fresh;
		int count = loader.result(fresh);
		if (count < 0) return -1;
		playlist = fresh;
		albums = buildAlbums(playlist);
		if (count > 0) settings.lastFolder = pendingFolder;
		return count;
	};

	if (!useConsole)
	{
		GuiSettings gs;
		gs.dark = settings.dark;
		gs.volume = settings.volume;
		gs.trayMode = settings.trayMode;
		auto search = [&](const std::string& query)
		{
			return searchTracks(playlist, query);
		};
		auto lyrics = [](const std::filesystem::path& p) { return readLyrics(p);};

		int gui = runGui(player, playlist, &albums, folderLoader, &gs, startFolder,search,lyrics);
		
		settings.dark = gs.dark;
		settings.volume = gs.volume;
		settings.trayMode = gs.trayMode;
		saveSettings(settings);
		return gui;
	}

	if (!startPlayingSong(player, playlist)) return -1;

	cout << "P=pause R=resume T=position +/- volume S=seek N=next B=previous M=move Q=quit" << endl;

	while (true)
	{
		if (_kbhit())
		{
			ch = _getch();
			if (ch == 0 || ch == static_cast <char>(0xE0))
			{
				ch = _getch();
				continue;
			}
			ch = static_cast<char>(tolower(static_cast<unsigned char>(ch)));
			if (ch == 'p')
			{
				player.pause();
			}
			else if (ch == 'r')
			{
				player.play();
			}
			else if (ch == 't')
			{
				player.position(pos);
				cout << "Current Position: " << pos << " seconds" << endl;
			}
			else if (ch == 'q')
			{
				break;
			}
			else if (ch == '+')
			{
				player.incVolume();
				cout << "Volume: " << player.getVolume() << endl;
			}
			else if (ch == '-')
			{
				player.decVolume();
				cout << "Volume: " << player.getVolume() << endl;
			}
			else if (ch == 's')
			{
				float newPos = 0;
				cout << "Enter new position in seconds: ";
				if (!(cin >> newPos))
				{
					cin.clear();
					cin.ignore(numeric_limits<streamsize>::max(), '\n');
					cout << "Please enter a number." << endl;
				}
				else if (!(player.seek(newPos)))
				{
					cout << "Invalid time. Please enter a value between 0 and " << player.getLength() << " seconds." << endl;
				}
			}
			else if (ch == 'n')
			{
				if (playlist.next())
				{
					startPlayingSong(player, playlist);
				}
				else
				{
					cout << "No next track in playlist." << endl;
				}
			}
			else if (ch == 'b')
			{
				if (playlist.previous())
				{
					startPlayingSong(player, playlist);
				}
				else
				{
					cout << "No previous track in playlist." << endl;
				}
			}
			else if (ch == 'm')
			{
				int index = 0;
				cout << "Enter track index (0 to " << playlist.size() - 1 << "): ";
				if (!(cin >> index))
				{
					cin.clear();
					cin.ignore(numeric_limits<streamsize>::max(), '\n');
					cout << "Please enter a number." << endl;
				}
				else if (index < 0 || index >= playlist.size())
				{
					cout << "Invalid index. Please enter a value between 0 and " << playlist.size() - 1 << "." << endl;
				}
				else
				{
					playlist.select(index);
					startPlayingSong(player, playlist);
				}
			}
		}
		if (player.hasTrack() && player.endOfSong())
		{
			if (playlist.next())
			{
				startPlayingSong(player, playlist);
			}
			else
			{
				cout << "The playlist ended" << endl;
				break;
			}
		}

		this_thread::sleep_for(chrono::milliseconds(100));
	}

	return 0;
}