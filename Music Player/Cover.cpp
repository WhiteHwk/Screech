#include "Cover.h"

#include <taglib/fileref.h>
#include <taglib/tbytevector.h>
#include <taglib/tvariant.h>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_FAILURE_USERMSG
#include "third_party/stb_image.h"

#include <algorithm>
#include <cstdint>

namespace
{
	// Finds the picture bytes in the file's tags. Prefers the "Front Cover" if there are several.
	bool extractPictureBytes(const std::filesystem::path& file, TagLib::ByteVector& bytes)
	{
		TagLib::FileRef f(file.c_str(), false);   // false = don't bother reading the audio properties
		if (f.isNull()) return false;

		const auto pictures = f.complexProperties("PICTURE");
		bool found = false;
		for (const auto& pic : pictures)
		{
			TagLib::ByteVector data = pic.value("data").toByteVector();
			if (data.isEmpty()) continue;

			const bool isFront = pic.value("pictureType").toString() == "Front Cover";
			if (!found || isFront)
			{
				bytes = data;
				found = true;
			}
			if (isFront) break;
		}
		return found;
	}
}

bool loadCoverPixels(const std::filesystem::path& file, int maxSize, CoverPixels& out)
{
	TagLib::ByteVector bytes;
	if (!extractPictureBytes(file, bytes)) return false;
	return decodeImageBytes(reinterpret_cast<const unsigned char*>(bytes.data()), bytes.size(), maxSize, out);
}

bool decodeImageBytes(const unsigned char* data, size_t size, int maxSize, CoverPixels& out)
{
	int w = 0, h = 0, channels = 0;
	unsigned char* pixels = stbi_load_from_memory(data, static_cast<int>(size), &w, &h, &channels, 4);
	if (!pixels) return false;
	if (w <= 0 || h <= 0) { stbi_image_free(pixels); return false; }

	// Shrink by a whole number (2x, 3x ...) with a simple box filter. Keeps big covers
	// from using lots of video memory.
	const int factor = std::max(1, (std::max(w, h) + maxSize - 1) / maxSize);
	const int nw = std::max(1, w / factor);
	const int nh = std::max(1, h / factor);

	out.width = nw;
	out.height = nh;
	out.rgba.assign(static_cast<size_t>(nw) * nh * 4, 255);

	for (int y = 0; y < nh; ++y)
	{
		for (int x = 0; x < nw; ++x)
		{
			unsigned sum[4] = { 0, 0, 0, 0 };
			for (int dy = 0; dy < factor; ++dy)
			{
				for (int dx = 0; dx < factor; ++dx)
				{
					const unsigned char* p = pixels + (static_cast<size_t>(y * factor + dy) * w + (x * factor + dx)) * 4;
					for (int c = 0; c < 4; ++c) sum[c] += p[c];
				}
			}
			unsigned char* q = out.rgba.data() + (static_cast<size_t>(y) * nw + x) * 4;
			const unsigned n = static_cast<unsigned>(factor * factor);
			for (int c = 0; c < 4; ++c) q[c] = static_cast<unsigned char>(sum[c] / n);
		}
	}
	stbi_image_free(pixels);

	// average colour (sampled on a coarse grid; it only tints the background and the record label)
	uint64_t r = 0, g = 0, b = 0, count = 0;
	const int stepX = std::max(1, nw / 32), stepY = std::max(1, nh / 32);
	for (int y = 0; y < nh; y += stepY)
	{
		for (int x = 0; x < nw; x += stepX)
		{
			const unsigned char* p = out.rgba.data() + (static_cast<size_t>(y) * nw + x) * 4;
			r += p[0]; g += p[1]; b += p[2];
			++count;
		}
	}
	if (count == 0) count = 1;
	out.avgR = static_cast<unsigned char>(r / count);
	out.avgG = static_cast<unsigned char>(g / count);
	out.avgB = static_cast<unsigned char>(b / count);
	return true;
}