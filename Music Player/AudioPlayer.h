#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "third_party/miniaudio.h"
#include <string>
#include <filesystem>

class AudioPlayer
{
private:
	ma_engine engine;
	ma_sound sound;
	bool soundLoaded = false;
	bool engineReady = false;
	float volume = 1.0f;
public:
	AudioPlayer();
	~AudioPlayer();
	AudioPlayer(const AudioPlayer&) = delete;
	AudioPlayer& operator=(const AudioPlayer&) = delete;

	bool load(const std::filesystem::path& path);
	void play();
	void pause();
	float getLength();
	bool seek(float sec);
	void position(float& sec);
	void setVolume(float v);
	void incVolume(){ setVolume(volume + 0.1f); }
	void decVolume(){ setVolume(volume - 0.1f); }
	float getVolume() const { return volume; }
	bool endOfSong();
	bool hasTrack() const { return soundLoaded; };
	bool isPlaying() const { return soundLoaded && ma_sound_is_playing(&sound) != 0; }
};