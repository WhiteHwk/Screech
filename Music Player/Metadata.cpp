#include "Metadata.h"
#include <taglib/fileref.h>
#include <taglib/tag.h>
#include <taglib/tpropertymap.h>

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
		track.trackNumber = static_cast<int>(tag->track());
		track.year = static_cast<int>(tag->year());

		TagLib::PropertyMap props = f.file()->properties();
		if (props.contains("ALBUMARTIST") && !props["ALBUMARTIST"].isEmpty())
		{
			track.albumArtist = props["ALBUMARTIST"].front().toCString(true);
		}
		if (props.contains("DISCNUMBER") && !props["DISCNUMBER"].isEmpty())
		{
			track.discNumber = static_cast<int>(props["DISCNUMBER"].front().toInt());
		}
	}
	return true;
}
