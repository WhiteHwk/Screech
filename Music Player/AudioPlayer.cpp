#define MINIAUDIO_IMPLEMENTATION
#include "AudioPlayer.h"
#include <iostream>

AudioPlayer::AudioPlayer() : engine()
{
	ma_result result = ma_engine_init(NULL, &engine);
	engineReady = (result == MA_SUCCESS);
	if (result != MA_SUCCESS)
	{
		std::cout << "Failed to initialize audio engine: " << result << std::endl;
	}
}

bool AudioPlayer::load(const std::filesystem::path& path)
{
	if (!engineReady) return false;
	if (soundLoaded)
	{
		ma_sound_uninit(&sound);
		soundLoaded = false;
	}
	#ifdef  _WIN32
		ma_result result = ma_sound_init_from_file_w(&engine, path.c_str(), MA_SOUND_FLAG_STREAM, NULL, NULL, &sound);
	#else
		ma_result result = ma_sound_init_from_file(&engine, path.c_str(), MA_SOUND_FLAG_STREAM, NULL, NULL, &sound);
	#endif
	if (result != MA_SUCCESS)
	{
		return false;
	}
	ma_sound_set_volume(&sound, volume);
	soundLoaded = true;
	return true;
}
void AudioPlayer::play()
{
	if (!soundLoaded) return;
	ma_sound_start(&sound);
}
void AudioPlayer::pause()
{
	if (!soundLoaded) return;
	ma_sound_stop(&sound);
}
float AudioPlayer::getLength()
{
	if (!soundLoaded) return 0.0f;
	float len = 0;
	ma_result result = ma_sound_get_length_in_seconds(&sound, &len);
	if (result != MA_SUCCESS)
	{
		std::cout << "Failed to get sound length: " << ma_result_description(result) << std::endl;
		return 0.0f;
	}
	return len;
}
bool AudioPlayer::seek(float sec)
{
	if (!soundLoaded) return false;
	ma_uint32 fileRate = 0;
	ma_result result = ma_sound_get_data_format(&sound, NULL, NULL, &fileRate, NULL, 0);
	if (result != MA_SUCCESS || fileRate == 0)
	{
		return false;

	}
	if (sec >= 0.0f && sec <= getLength())
	{
		ma_sound_seek_to_pcm_frame(&sound, static_cast<ma_uint64>(sec * fileRate));
		return true;
	}
	else return false;
}
void AudioPlayer::position(float& sec)
{
	if (!soundLoaded) return;
	ma_sound_get_cursor_in_seconds(&sound, &sec);
}
void AudioPlayer::setVolume(float v)
{
	if (v < 0.0f) v = 0.0f;
	if (v > 1.0f) v = 1.0f;
	volume = v;
	if (soundLoaded) ma_sound_set_volume(&sound, v);
}
bool AudioPlayer::endOfSong()
{
	if (!soundLoaded) return true;
	return ma_sound_at_end(&sound);
}
AudioPlayer::~AudioPlayer()
{
	if (soundLoaded) { ma_sound_uninit(&sound); }
	if (engineReady) { ma_engine_uninit(&engine); }
}


