#include "Metadata.h"
#include <taglib/fileref.h>
#include <taglib/tag.h>

bool readMetadata(Track& track)
{
	TagLib::FileRef f(track.filePath.c_str());
	if (f.isNull()) return false;
	if (f.audioProperties())
	{
		track.duration = static_cast<float>(f.audioProperties()->lengthInMilliseconds()) / 1000.0f;
	}
	TagLib::Tag* tag = f.tag();
	if (tag)
	{
		if(!tag->title().isEmpty()) track.title = tag->title().toCString(true);
		if(!tag->artist().isEmpty()) track.artist = tag->artist().toCString(true);
		if(!tag->album().isEmpty()) track.album = tag->album().toCString(true);
	}
	return true;
}
