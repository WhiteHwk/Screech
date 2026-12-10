#include "Playlist.h"

const Track* Playlist::current() const
{
	int count = static_cast<int>(tracks.size());
	if (currentTrack <0 || currentTrack>count - 1 || tracks.empty()) return nullptr;
	return &tracks[currentTrack];

}
const Track* Playlist::at(int index) const
{
	if (index < 0 || index >= static_cast<int>(tracks.size())) return nullptr;
	return &tracks[index];
}
void Playlist::add(const Track& song)
{
	tracks.push_back(song);
	if (currentTrack == -1) {
		currentTrack = 0;
		return;
	}
}
int Playlist::size() const
{
	int count = static_cast<int>(tracks.size());
	return count;
}
bool Playlist::next()
{
	int count = static_cast<int>(tracks.size());
	if (currentTrack < count - 1) {
		currentTrack++;
		return true;
	}
	return false;
}
bool Playlist::previous()
{
	if (currentTrack > 0) {
		currentTrack--;
		return true;
	}
	return false;
}
void Playlist::remove(int index)
{
	int count = static_cast<int>(tracks.size());
	if (index >= 0 && index < count)
	{
		tracks.erase(tracks.begin() + index);
		count = static_cast<int>(tracks.size());
		if (count == 0)                   currentTrack = -1;
		else if (index < currentTrack)    currentTrack--;
		else if (currentTrack >= count)   currentTrack = count - 1;
	}
}
void Playlist::select(int index)
{
	int count = static_cast<int>(tracks.size());
	if (index >= 0 && index < count)
	{
		currentTrack = index;
	}
}
bool Playlist::endOfPlaylist() const
{
	int count = static_cast<int>(tracks.size());
	return currentTrack >= count - 1;
}
void Playlist::sortByName()
{
	std::stable_sort(tracks.begin(), tracks.end(), [](const Track& a, const Track& b) {
		return a.title < b.title;
		});
}