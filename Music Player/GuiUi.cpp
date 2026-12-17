// GuiUi.cpp - draws the player: hero album + vinyl, bookshelf of tracks, mini player.
// Only needs Dear ImGui (imgui.h). All window / DirectX code lives in Gui.cpp.

#include "GuiUi.h"
#include <chrono>

#include "AudioPlayer.h"
#include "Playlist.h"
#include "Track.h"
#include "Album.h"

#include <imgui.h>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <string>
#include <vector>

// ---------------------------------------------------------------------------
// small helpers
// ---------------------------------------------------------------------------
namespace
{
	const float kPi = 3.14159265358979f;

	const ImU32 kInkDark = IM_COL32(22, 20, 34, 255);   // fixed dark ink (text on the coloured book spines)
	const ImU32 kWhite = IM_COL32(255, 255, 255, 255);

	// Everything that changes between the light and the dark theme.
	struct Palette
	{
		ImU32 ink;         // main text, buttons, play button
		ImU32 muted;       // secondary text
		ImU32 onInk;       // text/icons drawn on top of `ink`
		ImU32 bgTop, bgBottom;
		ImU32 card;        // the floating mini player
		ImU32 cardEdge;
		ImU32 thumb;       // empty thumbnail
		ImU32 track;       // empty part of the seek/volume bars
		ImU32 ledge;       // front of the shelf board
		ImU32 ledgeEdge;   // its bright top edge
		ImU32 ledgeShade;  // soft shade under it
		ImU32 shadow;      // colour of the soft shadows
		ImU32 arm;         // tonearm
		ImU32 button;      // theme button surface
		float shadowGain;  // dark backgrounds need stronger shadows to show
		float glow;        // strength of the glow behind the album
	};

	const Palette kLight = {
		IM_COL32(22, 20, 34, 255),  IM_COL32(124, 121, 142, 255), IM_COL32(255, 255, 255, 255),
		IM_COL32(236, 232, 248, 255), IM_COL32(249, 248, 253, 255),
		IM_COL32(255, 255, 255, 238), IM_COL32(255, 255, 255, 255),
		IM_COL32(226, 224, 236, 255), IM_COL32(222, 220, 234, 255),
		IM_COL32(244, 243, 250, 255), IM_COL32(255, 255, 255, 255), IM_COL32(60, 50, 120, 34),
		IM_COL32(40, 34, 90, 255), IM_COL32(42, 40, 52, 255), IM_COL32(255, 255, 255, 255),
		1.0f, 0.020f };

	// Dark theme: "midnight indigo" - the same violet-tinted family as the light theme, so the
	// two feel like day and night of the same room. Text is a soft lavender white (never pure
	// white, which glares on dark), shadows are black and stronger.
	const Palette kDark = {
		IM_COL32(236, 233, 247, 255), IM_COL32(150, 146, 174, 255), IM_COL32(22, 20, 34, 255),
		IM_COL32(30, 27, 48, 255),    IM_COL32(13, 12, 22, 255),
		IM_COL32(38, 35, 60, 238),    IM_COL32(255, 255, 255, 22),
		IM_COL32(52, 49, 76, 255),    IM_COL32(60, 57, 88, 255),
		IM_COL32(40, 37, 62, 255),    IM_COL32(255, 255, 255, 26), IM_COL32(0, 0, 0, 90),
		IM_COL32(0, 0, 8, 255),       IM_COL32(205, 202, 226, 255), IM_COL32(44, 41, 68, 255),
		2.4f, 0.040f };

	// The palette in use this frame (a blend of kLight and kDark while the theme is changing).
	Palette P = kLight;

	// UTF-8 for the middle dot, written as bytes so the source file encoding never matters.
	const char* const kDot = " \xC2\xB7 ";

	// "1 TRACK" / "3 TRACKS"
	std::string TrackCount(int n) { return std::to_string(n) + (n == 1 ? " TRACK" : " TRACKS"); }

	inline float Clamp01(float v) { return std::max(0.0f, std::min(1.0f, v)); }
	inline float Clampf(float v, float lo, float hi) { return std::max(lo, std::min(hi, v)); }
	inline float Lerp(float a, float b, float t) { return a + (b - a) * t; }

	// Multiply the alpha of a colour.
	ImU32 Fade(ImU32 c, float k)
	{
		const ImU32 a = static_cast<ImU32>(((c >> IM_COL32_A_SHIFT) & 0xFF) * Clamp01(k));
		return (c & ~IM_COL32_A_MASK) | (a << IM_COL32_A_SHIFT);
	}

	ImU32 Mix(ImU32 a, ImU32 b, float t)
	{
		auto ch = [&](int shift)
			{
				const float x = static_cast<float>((a >> shift) & 0xFF);
				const float y = static_cast<float>((b >> shift) & 0xFF);
				return static_cast<ImU32>(Lerp(x, y, t) + 0.5f);
			};
		return (ch(IM_COL32_R_SHIFT) << IM_COL32_R_SHIFT) | (ch(IM_COL32_G_SHIFT) << IM_COL32_G_SHIFT) |
			(ch(IM_COL32_B_SHIFT) << IM_COL32_B_SHIFT) | (ch(IM_COL32_A_SHIFT) << IM_COL32_A_SHIFT);
	}

	Palette BlendPalette(float t)
	{
		Palette r = kLight;
		r.ink = Mix(kLight.ink, kDark.ink, t);
		r.muted = Mix(kLight.muted, kDark.muted, t);
		r.onInk = Mix(kLight.onInk, kDark.onInk, t);
		r.bgTop = Mix(kLight.bgTop, kDark.bgTop, t);
		r.bgBottom = Mix(kLight.bgBottom, kDark.bgBottom, t);
		r.card = Mix(kLight.card, kDark.card, t);
		r.cardEdge = Mix(kLight.cardEdge, kDark.cardEdge, t);
		r.thumb = Mix(kLight.thumb, kDark.thumb, t);
		r.track = Mix(kLight.track, kDark.track, t);
		r.ledge = Mix(kLight.ledge, kDark.ledge, t);
		r.ledgeEdge = Mix(kLight.ledgeEdge, kDark.ledgeEdge, t);
		r.ledgeShade = Mix(kLight.ledgeShade, kDark.ledgeShade, t);
		r.shadow = Mix(kLight.shadow, kDark.shadow, t);
		r.arm = Mix(kLight.arm, kDark.arm, t);
		r.button = Mix(kLight.button, kDark.button, t);
		r.shadowGain = Lerp(kLight.shadowGain, kDark.shadowGain, t);
		r.glow = Lerp(kLight.glow, kDark.glow, t);
		return r;
	}

	ImU32 Hsv(float h, float s, float v, float a = 1.0f)
	{
		float r, g, b;
		ImGui::ColorConvertHSVtoRGB(h, s, v, r, g, b);
		return IM_COL32(static_cast<int>(r * 255.0f + 0.5f), static_cast<int>(g * 255.0f + 0.5f),
			static_cast<int>(b * 255.0f + 0.5f), static_cast<int>(a * 255.0f + 0.5f));
	}

	float Luma(ImU32 c)
	{
		const float r = ((c >> IM_COL32_R_SHIFT) & 0xFF) / 255.0f;
		const float g = ((c >> IM_COL32_G_SHIFT) & 0xFF) / 255.0f;
		const float b = ((c >> IM_COL32_B_SHIFT) & 0xFF) / 255.0f;
		return 0.2126f * r + 0.7152f * g + 0.0722f * b;
	}


	// FNV-1a: the same text always gives the same colours, on every machine.
	uint32_t Hash(const std::string& str)
	{
		uint32_t h = 2166136261u;
		for (unsigned char c : str)
		{
			h ^= c;
			h *= 16777619u;
		}
		return h;
	}

	uint32_t TrackKey(const Track& t) { return Hash(t.title + "|" + t.artist + "|" + t.album); }

	std::string UpperAscii(std::string str)
	{
		for (char& c : str)
			if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 32);
		return str;
	}

	std::string FormatTime(float seconds)
	{
		if (seconds < 0.0f) seconds = 0.0f;
		const int total = static_cast<int>(seconds + 0.5f);
		char buf[24];
		std::snprintf(buf, sizeof buf, "%d:%02d", total / 60, total % 60);
		return buf;
	}

	// ---- text ----------------------------------------------------------------

	float TextW(const UiFont& f, const char* text) { return f.font->CalcTextSizeA(f.size, FLT_MAX, 0.0f, text).x; }

	void PutText(ImDrawList* dl, const UiFont& f, ImVec2 p, ImU32 col, const char* text)
	{
		dl->AddText(f.font, f.size, p, col, text);
	}

	void PutTextRight(ImDrawList* dl, const UiFont& f, float rightX, float y, ImU32 col, const char* text)
	{
		PutText(dl, f, ImVec2(rightX - TextW(f, text), y), col, text);
	}

	void PutTextCenter(ImDrawList* dl, const UiFont& f, float cx, float y, ImU32 col, const char* text)
	{
		PutText(dl, f, ImVec2(cx - TextW(f, text) * 0.5f, y), col, text);
	}

	// Cut the text (on a character boundary) until it fits, adding "..." when shortened.
	std::string Fit(const UiFont& f, const std::string& text, float maxW)
	{
		if (TextW(f, text.c_str()) <= maxW) return text;
		std::string base = text;
		while (!base.empty())
		{
			size_t i = base.size() - 1;
			while (i > 0 && (static_cast<unsigned char>(base[i]) & 0xC0) == 0x80) --i;  // step back over UTF-8 continuation bytes
			base.erase(i);
			const std::string candidate = base + "...";
			if (TextW(f, candidate.c_str()) <= maxW) return candidate;
		}
		return std::string();
	}

	// Greedy word wrap. `fits` is false if a word was too wide or the text needed more than maxLines.
	std::vector<std::string> WrapLines(const UiFont& f, const std::string& text, float maxW, int maxLines, bool& fits)
	{
		fits = true;
		std::vector<std::string> words, lines;
		std::string word;
		for (char c : text)
		{
			if (c == ' ')
			{
				if (!word.empty()) words.push_back(word);
				word.clear();
			}
			else
				word += c;
		}
		if (!word.empty()) words.push_back(word);

		std::string cur;
		for (const std::string& w : words)
		{
			if (TextW(f, w.c_str()) > maxW) fits = false;
			const std::string trial = cur.empty() ? w : cur + " " + w;
			if (cur.empty() || TextW(f, trial.c_str()) <= maxW)
				cur = trial;
			else
			{
				lines.push_back(cur);
				cur = w;
			}
		}
		if (!cur.empty()) lines.push_back(cur);

		if (static_cast<int>(lines.size()) > maxLines)
		{
			fits = false;
			std::string rest = lines[maxLines - 1];
			for (size_t j = maxLines; j < lines.size(); ++j) rest += " " + lines[j];
			lines.resize(maxLines);
			lines[maxLines - 1] = rest;
		}
		for (std::string& l : lines) l = Fit(f, l, maxW);
		return lines;
	}

	// Text that reads from the bottom up, like the writing on a book spine.
	// `anchor` is the bottom-left corner of the rotated text block.
	void VerticalText(ImDrawList* dl, const UiFont& f, ImVec2 anchor, ImU32 col, const char* text)
	{
		dl->PushClipRectFullScreen();  // the glyphs are laid out unrotated first, so never clip them here
		const int first = dl->VtxBuffer.Size;
		dl->AddText(f.font, f.size, ImVec2(0.0f, 0.0f), col, text);
		for (int i = first; i < dl->VtxBuffer.Size; ++i)
		{
			const ImVec2 p = dl->VtxBuffer[i].pos;
			dl->VtxBuffer[i].pos = ImVec2(anchor.x + p.y, anchor.y - p.x);
		}
		dl->PopClipRect();
	}

	// ---- shapes --------------------------------------------------------------

	// A cheap soft shadow: a few translucent rectangles growing outwards.
	// Fades (and moves) everything drawn into `dl` since vertex number `from`. It is how a whole group of
	// shapes and text appears gently, without touching each draw call.
	void FadeVertices(ImDrawList* dl, int from, float alpha, float dy)
	{
		for (int i = from; i < dl->VtxBuffer.Size; ++i)
		{
			ImDrawVert& v = dl->VtxBuffer.Data[i];
			const ImU32 a = static_cast<ImU32>(static_cast<float>(v.col >> 24) * alpha + 0.5f);
			v.col = (v.col & 0x00FFFFFFu) | (a << 24);
			v.pos.y += dy;
		}
	}

	void SoftShadow(ImDrawList* dl, ImVec2 a, ImVec2 b, float rounding, float spread, float strength, float yOffset)
	{
		const int layers = 7;
		for (int i = layers; i >= 1; --i)
		{
			const float g = spread * static_cast<float>(i) / layers;
			const float alpha = strength * P.shadowGain * (1.0f - static_cast<float>(i) / (layers + 1)) / layers * 2.2f;
			dl->AddRectFilled(ImVec2(a.x - g, a.y - g + yOffset), ImVec2(b.x + g, b.y + g + yOffset),
				Fade(P.shadow, alpha), rounding + g);
		}
	}

	const ImU32 kSpinePalette[] = {
		IM_COL32(232, 163, 61, 255), IM_COL32(59, 125, 216, 255),  IM_COL32(47, 166, 160, 255),
		IM_COL32(106, 168, 79, 255), IM_COL32(232, 106, 160, 255), IM_COL32(192, 57, 43, 255),
		IM_COL32(40, 52, 110, 255),  IM_COL32(242, 230, 201, 255), IM_COL32(142, 91, 208, 255),
		IM_COL32(242, 107, 56, 255), IM_COL32(77, 77, 86, 255),    IM_COL32(121, 199, 227, 255),
	};
	const int kSpinePaletteSize = static_cast<int>(sizeof(kSpinePalette) / sizeof(kSpinePalette[0]));

	struct CoverColors
	{
		ImU32 dark, light, glow;
	};

	CoverColors CoverPalette(uint32_t h)
	{
		const float h1 = static_cast<float>(h % 360) / 360.0f;
		const float h2 = std::fmod(h1 + 0.07f + static_cast<float>((h >> 9) % 20) / 200.0f, 1.0f);
		const float sat = 0.55f + static_cast<float>((h >> 4) % 30) / 100.0f;
		const float v1 = 0.20f + static_cast<float>((h >> 12) % 18) / 100.0f;
		const float v2 = 0.52f + static_cast<float>((h >> 16) % 34) / 100.0f;
		CoverColors c;
		c.dark = Hsv(h1, sat, v1);
		c.light = Hsv(h2, sat * 0.85f, v2);
		c.glow = Mix(Hsv(h2, 0.35f, 1.0f), kWhite, 0.55f);
		return c;
	}

	// Colours for a track: taken from its real cover if there is one, otherwise the generated palette.
	CoverColors ColorsFor(CoverProvider* provider, const Track& t)
	{
		CoverImage img;
		if (provider && provider->get(t.filePath, img))
		{
			const ImU32 base = static_cast<ImU32>(img.color);
			CoverColors c;
			c.dark = Mix(base, IM_COL32(8, 8, 20, 255), 0.55f);
			c.light = Mix(base, kWhite, 0.12f);
			c.glow = Mix(base, kWhite, 0.60f);
			return c;
		}
		// cover still decoding in the background: neutral colours (not the generated ones, they would flash)
		if (provider && !t.filePath.empty() && !provider->failed(t.filePath))
		{
			CoverColors c;
			c.dark = IM_COL32(34, 34, 44, 255);
			c.light = IM_COL32(120, 120, 134, 255);
			c.glow = IM_COL32(200, 200, 210, 255);
			return c;
		}
		return CoverPalette(TrackKey(t));
	}

	bool InRect(ImVec2 p, float x0, float y0, float x1, float y1) { return p.x >= x0 && p.x <= x1 && p.y >= y0 && p.y <= y1; }

	// UTF-8 file extension without the dot, upper-case ("MP3").
	std::string ExtLabel(const Track& t)
	{
		std::string e = t.filePath.extension().string();
		if (!e.empty() && e[0] == '.') e.erase(0, 1);
		return UpperAscii(e);
	}

	bool LocalTime(std::tm& out)
	{
		const std::time_t now = std::time(nullptr);
#ifdef _WIN32
		return localtime_s(&out, &now) == 0;
#else
		return localtime_r(&now, &out) != nullptr;
#endif
	}

	const ImWchar kLatinRanges[] = { 0x0020, 0x017F, 0x2000, 0x206F, 0x20AC, 0x20AC, 0 };
	const ImWchar kIndicRanges[] = { 0x0900, 0x097F, 0 };

	UiFont AddOneFont(const std::string& file, const std::string& indic, float px, bool mergeIndic)
	{
		ImGuiIO& io = ImGui::GetIO();
		UiFont r;
		r.size = px;
		if (!file.empty() && std::filesystem::exists(file))
		{
			r.font = io.Fonts->AddFontFromFileTTF(file.c_str(), px, nullptr, kLatinRanges);
			if (r.font && mergeIndic && !indic.empty() && std::filesystem::exists(indic))
			{
				ImFontConfig cfg;
				cfg.MergeMode = true;  // adds Devanagari glyphs to the font we just loaded
				io.Fonts->AddFontFromFileTTF(indic.c_str(), px, &cfg, kIndicRanges);
			}
		}
		if (!r.font)
		{
			ImFontConfig cfg;
			cfg.SizePixels = px;
			r.font = io.Fonts->AddFontDefault(&cfg);
		}
		return r;
	}
}  // namespace

// ---------------------------------------------------------------------------
// lyrics text -> lines
// ---------------------------------------------------------------------------
namespace
{
	std::string TrimSpaces(const std::string& s)
	{
		size_t a = 0, b = s.size();
		while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r')) ++a;
		while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r')) --b;
		return s.substr(a, b - a);
	}

	// "mm:ss", "mm:ss.xx" or "mm:ss:xx" -> seconds
	bool ParseStamp(const std::string& tag, float& seconds)
	{
		size_t i = 0;
		auto number = [&](double& v) -> bool
			{
				if (i >= tag.size() || tag[i] < '0' || tag[i] > '9') return false;
				v = 0.0;
				while (i < tag.size() && tag[i] >= '0' && tag[i] <= '9') v = v * 10.0 + (tag[i++] - '0');
				return true;
			};
		double m = 0, sec = 0;
		if (!number(m) || i >= tag.size() || tag[i] != ':') return false;
		++i;
		if (!number(sec)) return false;
		double frac = 0.0;
		if (i < tag.size() && (tag[i] == '.' || tag[i] == ':'))
		{
			++i;
			double div = 1.0;
			while (i < tag.size() && tag[i] >= '0' && tag[i] <= '9') { frac = frac * 10.0 + (tag[i++] - '0'); div *= 10.0; }
			frac /= div;
		}
		if (i != tag.size()) return false;
		seconds = static_cast<float>(m * 60.0 + sec + frac);
		return true;
	}

	// [ar:Artist], [ti:Title], [offset:200] ... (letters, then a colon)
	bool IsMetaTag(const std::string& tag)
	{
		size_t i = 0;
		while (i < tag.size() && std::isalpha(static_cast<unsigned char>(tag[i]))) ++i;
		return i > 0 && i < tag.size() && tag[i] == ':';
	}

	// Reads the lyrics text. Lines with [mm:ss.xx] time tags (LRC) make the lyrics "synced"; without any
	// tag they are plain text.
	void ParseLyrics(std::string raw, std::vector<LyricLine>& out, bool& synced)
	{
		out.clear();
		synced = false;
		if (raw.size() >= 3 && static_cast<unsigned char>(raw[0]) == 0xEF && static_cast<unsigned char>(raw[1]) == 0xBB &&
			static_cast<unsigned char>(raw[2]) == 0xBF)
			raw.erase(0, 3);   // UTF-8 byte order mark

		std::vector<LyricLine> timed, plain;
		float offset = 0.0f;
		size_t start = 0;
		while (start <= raw.size())
		{
			size_t end = raw.find('\n', start);
			if (end == std::string::npos) end = raw.size();
			std::string line = raw.substr(start, end - start);
			start = end + 1;

			std::vector<float> times;
			bool sawMeta = false;
			size_t pos = 0;
			while (pos < line.size() && line[pos] == '[')
			{
				const size_t close = line.find(']', pos);
				if (close == std::string::npos) break;
				const std::string tag = line.substr(pos + 1, close - pos - 1);
				float t = 0.0f;
				if (ParseStamp(tag, t)) times.push_back(t);
				else if (IsMetaTag(tag))
				{
					sawMeta = true;
					if (tag.compare(0, 7, "offset:") == 0) offset = static_cast<float>(std::atof(tag.c_str() + 7)) / 1000.0f;
				}
				else break;   // something like [Chorus]: that is part of the text
				pos = close + 1;
			}
			std::string text = line.substr(pos);

			// word-by-word tags <00:12.30> are not used: remove them
			for (size_t a = text.find('<'); a != std::string::npos; a = text.find('<', a))
			{
				const size_t b = text.find('>', a);
				if (b == std::string::npos || b - a > 12) break;
				text.erase(a, b - a + 1);
			}
			text = TrimSpaces(text);

			if (!times.empty())
			{
				for (float t : times) { LyricLine l; l.time = t; l.text = text; timed.push_back(l); }
			}
			else if (!(sawMeta && text.empty()))
			{
				LyricLine l;
				l.text = text;
				plain.push_back(l);
			}
		}

		if (!timed.empty())
		{
			for (LyricLine& l : timed) l.time = std::max(0.0f, l.time - offset);
			std::stable_sort(timed.begin(), timed.end(), [](const LyricLine& a, const LyricLine& b) { return a.time < b.time; });

			// Empty lines only mark where a line ends. Keep one (shown as "· · ·") only when the silence
			// after it is long, so short breaks between lines do not show dots.
			const float longGap = 8.0f;
			for (size_t i = 0; i < timed.size(); ++i)
			{
				if (!timed[i].text.empty()) { out.push_back(timed[i]); continue; }
				if (i + 1 >= timed.size()) continue;                       // an empty marker at the very end
				if (timed[i + 1].time - timed[i].time < longGap) continue;  // short break: no dots
				if (!out.empty() && out.back().text.empty()) continue;      // never two dot lines in a row
				out.push_back(timed[i]);
			}
			// a long wait before the first line (an intro) also gets dots
			if (!out.empty() && !out.front().text.empty() && out.front().time >= longGap)
			{
				LyricLine gap;
				gap.time = 0.0f;
				out.insert(out.begin(), gap);
			}
			synced = !out.empty();
			return;
		}

		// plain text: drop blank lines at the ends and keep at most one blank line in a row
		for (const LyricLine& l : plain)
		{
			if (l.text.empty() && (out.empty() || out.back().text.empty())) continue;
			out.push_back(l);
		}
		while (!out.empty() && out.back().text.empty()) out.pop_back();
	}
}  // namespace

// ---------------------------------------------------------------------------
// fonts
// ---------------------------------------------------------------------------
void LoadUiFonts(UiFonts& out, float dpi, const UiFontFiles& files)
{
	// The first font added becomes ImGui's default (used for tooltips).
	out.body = AddOneFont(files.regular, files.indic, 15.0f * dpi, true);
	out.bold = AddOneFont(files.bold, files.indic, 15.0f * dpi, true);
	out.caption = AddOneFont(files.regular, files.indic, 12.0f * dpi, true);
	out.mono = AddOneFont(files.mono, files.indic, 12.0f * dpi, true);
	out.spine = AddOneFont(files.bold, files.indic, 11.0f * dpi, true);
	out.clock = AddOneFont(files.bold, files.indic, 26.0f * dpi, false);
	out.lyric = AddOneFont(files.bold, files.indic, 22.0f * dpi, true);
	const float titleSizes[4] = { 46.0f, 38.0f, 30.0f, 24.0f };
	for (int i = 0; i < 4; ++i)
		out.title[i] = AddOneFont(files.black.empty() ? files.bold : files.black, files.indic, titleSizes[i] * dpi, true);
}

// ---------------------------------------------------------------------------
// PlayerUi
// ---------------------------------------------------------------------------
PlayerUi::PlayerUi(AudioPlayer& player, Playlist& playlist) : player_(player), playlist_(playlist) {}

void PlayerUi::setFonts(const UiFonts& fonts, float dpiScale)
{
	F_ = fonts;
	s_ = dpiScale;
}

// ---- actions --------------------------------------------------------------

bool PlayerUi::windowHot() const
{
	return !menuOpen_ && ImGui::IsWindowHovered();
}

void PlayerUi::showToast(const std::string& text, bool error)
{
	toast_ = text;
	toastError_ = error;
	toastUntil_ = (ImGui::GetCurrentContext() ? ImGui::GetTime() : 0.0) + 4.0;   // no ImGui while hidden in the tray
}

void PlayerUi::playCurrent()
{
	ended_ = false;
	seekDrag_ = false;
	pos_ = 0.0f;
	const Track* t = playlist_.current();
	if (!t) return;
	if (!player_.load(t->filePath))
	{
		curLen_ = 0.0f;
		if (loadRetries_ < 6)
		{
			// the file may be busy for a moment (another thread reading it, antivirus): try again shortly
			++loadRetries_;
			retryIndex_ = playlist_.currentIndex();
			retryAt_ = std::chrono::steady_clock::now() + std::chrono::milliseconds(250);
			return;
		}
		loadRetries_ = 0;
		showToast("Could not load: " + t->title);
		return;
	}
	loadRetries_ = 0;
	retryIndex_ = -1;
	player_.play();
	curLen_ = player_.getLength();
	if (curLen_ <= 0.0f) curLen_ = t->duration;
}

void PlayerUi::playIndex(int index)
{
	loadRetries_ = 0;
	retryIndex_ = -1;
	playlist_.select(index);
	playCurrent();
}

void PlayerUi::togglePlay()
{
	if (!player_.hasTrack())
	{
		playCurrent();
		return;
	}
	if (ended_)
	{
		player_.seek(0.0f);
		player_.play();
		ended_ = false;
		return;
	}
	if (player_.isPlaying())
		player_.pause();
	else
		player_.play();
}

// The track that plays after (+1) or before (-1) the current one, or -1 if there is none.
// While an album is being played this stays inside the album.
int PlayerUi::nextIndex(int direction) const
{
	const int cur = playlist_.currentIndex();
	if (!queue_.empty())
	{
		const auto it = std::find(queue_.begin(), queue_.end(), cur);
		if (it != queue_.end())
		{
			const int pos = static_cast<int>(it - queue_.begin()) + direction;
			return (pos >= 0 && pos < static_cast<int>(queue_.size())) ? queue_[pos] : -1;
		}
	}
	const int next = cur + direction;
	return (cur >= 0 && next >= 0 && next < playlist_.size()) ? next : -1;
}

namespace { constexpr int kRepeatOff = 0, kRepeatAll = 1, kRepeatOne = 2; }

void PlayerUi::pushHistory(int index)
{
	if (index < 0) return;
	history_.push_back(index);
	if (history_.size() > 256) history_.erase(history_.begin());
}

// Shuffle: a random song from what is being played (the album, or the whole library), skipping the
// current one and the ones heard most recently.
int PlayerUi::randomTrack()
{
	std::vector<int> pool;
	if (!queue_.empty())
		pool = queue_;
	else
		for (int i = 0; i < playlist_.size(); ++i) pool.push_back(i);

	const int cur = playlist_.currentIndex();
	const size_t recent = std::min(history_.size(), pool.size() / 2);
	std::vector<int> ok;
	for (int id : pool)
	{
		bool skip = id == cur;
		for (size_t k = 0; !skip && k < recent; ++k)
			if (history_[history_.size() - 1 - k] == id) skip = true;
		if (!skip) ok.push_back(id);
	}
	if (ok.empty())
		for (int id : pool) if (id != cur) ok.push_back(id);
	if (ok.empty()) return -1;
	return ok[rng_() % ok.size()];
}

int PlayerUi::pickNext(int direction)
{
	const bool wrap = repeat_ == kRepeatAll;
	const int first = queue_.empty() ? 0 : queue_.front();
	const int last = queue_.empty() ? playlist_.size() - 1 : queue_.back();
	if (direction > 0)
	{
		if (shuffle_) return randomTrack();
		int next = nextIndex(+1);
		if (next < 0 && wrap && playlist_.size() > 0) next = first;
		return next;
	}
	if (shuffle_)
	{
		if (!history_.empty())
		{
			const int back = history_.back();
			history_.pop_back();
			return back;
		}
		return randomTrack();
	}
	int prev = nextIndex(-1);
	if (prev < 0 && wrap && playlist_.size() > 0) prev = last;
	return prev;
}

bool PlayerUi::goNext()
{
	const int cur = playlist_.currentIndex();
	const int next = pickNext(+1);
	if (next < 0) return false;
	if (shuffle_) pushHistory(cur);
	playIndex(next);
	return true;
}

bool PlayerUi::canStep(int direction) const
{
	const int n = queue_.empty() ? playlist_.size() : static_cast<int>(queue_.size());
	if (n <= 0) return false;
	if (shuffle_) return direction > 0 ? n > 1 : (!history_.empty() || n > 1);
	return nextIndex(direction) >= 0 || repeat_ == kRepeatAll;
}

void PlayerUi::step(int direction)
{
	if (direction > 0)
	{
		goNext();
		return;
	}
	const int prev = pickNext(-1);
	if (prev >= 0) playIndex(prev);
}

void PlayerUi::mediaPause()
{
	if (player_.hasTrack() && player_.isPlaying()) togglePlay();
}

std::string PlayerUi::windowTitle() const
{
	const Track* t = playlist_.at(playlist_.currentIndex());
	if (!t || !player_.hasTrack() || t->title.empty()) return "Screech";
	return t->artist.empty() ? t->title : t->title + " - " + t->artist;
}

void PlayerUi::albumTracks(int albumIndex, std::vector<int>& out) const
{
	out.clear();
	if (!albums_ || albumIndex < 0 || albumIndex >= static_cast<int>(albums_->size())) return;
	const int n = playlist_.size();
	for (int id : (*albums_)[albumIndex].trackIds)
		if (id >= 0 && id < n) out.push_back(id);
}

// Plays an album from track number startPos; next/previous and the shelf then follow that album.
void PlayerUi::playAlbum(int albumIndex, int startPos)
{
	std::vector<int> ids;
	albumTracks(albumIndex, ids);
	if (ids.empty()) return;
	startPos = std::max(0, std::min(startPos, static_cast<int>(ids.size()) - 1));
	queue_ = ids;
	queueAlbum_ = albumIndex;
	lift_.clear();
	snapScroll_ = true;
	lastShelfIndex_ = -2;
	playIndex(queue_[startPos]);
}

// Back to "all songs in library order".
void PlayerUi::clearQueue()
{
	if (queue_.empty()) return;
	queue_.clear();
	queueAlbum_ = -1;
	lift_.clear();
	snapScroll_ = true;
	lastShelfIndex_ = -2;
}

void PlayerUi::libraryChanged()
{
	lastPrefetch_ = -2;
	history_.clear();
	clearQueue();
	openAlbum_ = -1;
	wallTarget_ = wallScroll_ = 0.0f;
	snapScroll_ = true;
	lastWallIndex_ = -2;
	refreshSearch();       // the typed text stays; what it matches is new
}

// ---- search --------------------------------------------------------------------------

void PlayerUi::openSearch()
{
	if (!search_) return;
	searchOpen_ = true;
	focusSearch_ = true;
}

void PlayerUi::closeSearch()
{
	searchOpen_ = false;
	searchBuf_[0] = '\0';
	refreshSearch();
}

void PlayerUi::setSearchText(const std::string& text)
{
	std::snprintf(searchBuf_, sizeof searchBuf_, "%s", text.c_str());
	searchOpen_ = true;
	refreshSearch();
}

// Asks the backend what matches the typed text and remembers the answer for the wall and the shelf.
void PlayerUi::refreshSearch()
{
	hitTracks_.clear();
	hitAlbums_.clear();
	hitFlag_.clear();
	searchActive_ = false;
	if (!search_) return;
	const std::string q = searchBuf_;
	if (q.find_first_not_of(" \t") == std::string::npos) return;   // nothing typed: show everything

	searchActive_ = true;
	hitTracks_ = search_(q);
	hitFlag_.assign(static_cast<size_t>(std::max(0, playlist_.size())), 0);
	for (int id : hitTracks_)
		if (id >= 0 && id < static_cast<int>(hitFlag_.size())) hitFlag_[id] = 1;
	if (hasAlbums())
		for (int ai = 0; ai < static_cast<int>(albums_->size()); ++ai)
			for (int id : (*albums_)[ai].trackIds)
				if (id >= 0 && id < static_cast<int>(hitFlag_.size()) && hitFlag_[id])
				{
					hitAlbums_.push_back(ai);
					break;
				}

	wallTarget_ = wallScroll_ = 0.0f;   // start from the top of the results
	snapScroll_ = true;
	lastWallIndex_ = lastShelfIndex_ = -2;
}

// The search box: a magnifier button that opens a rounded text field to the left of the clock.
void PlayerUi::drawSearch(ImDrawList* dl, float rightX, float leftLimit, float y0)
{
	if (!search_) return;
	const float s = s_;
	const float h = 28.0f * s;

	auto magnifier = [&](float cx, float cy, ImU32 col)
		{
			const float r = 5.2f * s;
			dl->AddCircle(ImVec2(cx, cy), r, col, 24, 1.7f * s);
			dl->AddLine(ImVec2(cx + r * 0.72f, cy + r * 0.72f), ImVec2(cx + r * 1.65f, cy + r * 1.65f), col, 1.9f * s);
		};

	if (!searchOpen_)
	{
		const float x = rightX - h;
		ImGui::SetCursorScreenPos(ImVec2(x, y0));
		if (ImGui::InvisibleButton("##searchopen", ImVec2(h, h))) openSearch();
		const bool hov = ImGui::IsItemHovered();
		if (hov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
		if (hov) dl->AddRectFilled(ImVec2(x, y0), ImVec2(x + h, y0 + h), Fade(P.ink, 0.06f), h * 0.5f);
		magnifier(x + h * 0.44f, y0 + h * 0.44f, hov ? P.ink : Fade(P.ink, 0.72f));
		return;
	}

	const float w = Clampf(rightX - leftLimit, 120.0f * s, 230.0f * s);
	const float x = rightX - w;
	dl->AddRectFilled(ImVec2(x, y0), ImVec2(x + w, y0 + h), Fade(P.ink, 0.06f), h * 0.5f);
	dl->AddRect(ImVec2(x, y0), ImVec2(x + w, y0 + h), Fade(P.ink, 0.38f), h * 0.5f, 0, 1.0f);
	magnifier(x + 15.0f * s, y0 + h * 0.44f, Fade(P.ink, 0.8f));

	// the text field itself (transparent: the rounded pill above is its background)
	const float padY = 4.0f * s;
	const float fieldH = F_.mono.size + 2.0f * padY;
	const float fx = x + 32.0f * s;
	const float fw = w - 32.0f * s - h;
	ImGui::SetCursorScreenPos(ImVec2(fx, y0 + (h - fieldH) * 0.5f));
	ImGui::SetNextItemWidth(fw);
	if (focusSearch_)
	{
		ImGui::SetKeyboardFocusHere();
		focusSearch_ = false;
	}
	ImGui::PushStyleColor(ImGuiCol_FrameBg, IM_COL32(0, 0, 0, 0));
	ImGui::PushStyleColor(ImGuiCol_Text, P.ink);
	ImGui::PushStyleColor(ImGuiCol_TextDisabled, Fade(P.ink, 0.45f));
	ImGui::PushStyleColor(ImGuiCol_TextSelectedBg, Fade(P.ink, 0.22f));
	ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0.0f, padY));
	ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0f);
#if IMGUI_VERSION_NUM >= 19200
	ImGui::PushFont(F_.mono.font, F_.mono.size);
#else
	ImGui::PushFont(F_.mono.font);
#endif
	const bool changed = ImGui::InputTextWithHint("##searchtext", "SEARCH", searchBuf_, sizeof searchBuf_);
	ImGui::PopFont();
	ImGui::PopStyleVar(2);
	ImGui::PopStyleColor(4);
	if (changed) refreshSearch();

	// the cross on the right clears the text and closes the box
	const float cx0 = x + w - h;
	ImGui::SetCursorScreenPos(ImVec2(cx0, y0));
	if (ImGui::InvisibleButton("##searchclose", ImVec2(h, h))) closeSearch();
	const bool xHov = ImGui::IsItemHovered();
	if (xHov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
	const ImVec2 c(cx0 + h * 0.5f, y0 + h * 0.5f);
	const float k = 3.6f * s;
	const ImU32 xc = xHov ? P.ink : Fade(P.ink, 0.65f);
	dl->AddLine(ImVec2(c.x - k, c.y - k), ImVec2(c.x + k, c.y + k), xc, 1.6f * s);
	dl->AddLine(ImVec2(c.x - k, c.y + k), ImVec2(c.x + k, c.y - k), xc, 1.6f * s);
}

void PlayerUi::openAlbum(int index)
{
	if (!albums_ || index < 0 || index >= static_cast<int>(albums_->size()))
	{
		openAlbum_ = -1;
		return;
	}
	openAlbum_ = index;
	shelfView_ = false;
	detailScroll_ = detailTarget_ = 0.0f;

	// only show an artist column when the tracks have different artists (a compilation)
	const Album& a = (*albums_)[index];
	detailShowArtist_ = false;
	for (int id : a.trackIds)
	{
		const Track* t = playlist_.at(id);
		if (t && t->artist != a.artist) { detailShowArtist_ = true; break; }
	}
}

void PlayerUi::updateAutoAdvance()
{
	// hasTrack() matters: a track that failed to load must not look like "finished".
	if (!player_.hasTrack() || ended_) return;
	if (player_.endOfSong())
	{
		if (repeat_ == kRepeatOne && playlist_.currentIndex() >= 0)
			playIndex(playlist_.currentIndex());   // play the same song again
		else if (!goNext())
			ended_ = true;  // last song finished: stay on it, paused at the end
	}
}

unsigned int PlayerUi::chromeBg() const { return BlendPalette(themeT_).bgTop; }
unsigned int PlayerUi::chromeInk() const { return BlendPalette(themeT_).ink; }

void PlayerUi::setDark(bool dark, bool instant)
{
	dark_ = dark;
	if (instant) themeT_ = dark ? 1.0f : 0.0f;
}

void PlayerUi::toggleShuffle()
{
	shuffle_ = !shuffle_;
	history_.clear();
	showToast(shuffle_ ? "Shuffle on" : "Shuffle off", false);
}

void PlayerUi::cycleRepeat()
{
	repeat_ = (repeat_ + 1) % 3;
	showToast(repeat_ == kRepeatOff ? "Repeat off" : repeat_ == kRepeatAll ? "Repeat all" : "Repeat this song", false);
}

void PlayerUi::handleShortcuts()
{
	const ImGuiIO& io = ImGui::GetIO();
	// Esc closes things one layer at a time: the menu, then the search box, then an album page
	if (ImGui::IsKeyPressed(ImGuiKey_Escape, false))
	{
		if (menuOpen_)
			menuOpen_ = false;
		else if (searchOpen_)
			closeSearch();
		else if (!shelfView_ && openAlbum_ >= 0)
			openAlbum_ = -1;
		else if (fullscreen_)
			fullscreenToggle_ = true;   // nothing else to close: leave full screen
	}
	if (ImGui::IsKeyPressed(ImGuiKey_F11, false)) fullscreenToggle_ = true;
	if (io.KeyCtrl && search_ && ImGui::IsKeyPressed(ImGuiKey_F, false)) openSearch();
	if (io.WantTextInput) return;   // typing in the search box: letters are not shortcuts
	if (ImGui::IsKeyPressed(ImGuiKey_Space, false)) togglePlay();
	if (ImGui::IsKeyPressed(ImGuiKey_RightArrow, false)) step(+1);
	if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow, false)) step(-1);
	if (ImGui::IsKeyPressed(ImGuiKey_UpArrow)) player_.setVolume(player_.getVolume() + 0.05f);
	if (ImGui::IsKeyPressed(ImGuiKey_DownArrow)) player_.setVolume(player_.getVolume() - 0.05f);
	if (ImGui::IsKeyPressed(ImGuiKey_T, false)) dark_ = !dark_;
	if (ImGui::IsKeyPressed(ImGuiKey_S, false)) toggleShuffle();
	if (ImGui::IsKeyPressed(ImGuiKey_R, false)) cycleRepeat();
	if (ImGui::IsKeyPressed(ImGuiKey_L, false) && lyricsFn_ && shelfView_) toggleLyrics();
}

// ---- layout ----------------------------------------------------------------

void PlayerUi::computeLayout(float W, float H)
{
	const float s = s_;
	Layout& L = L_;
	L.W = W;
	L.H = H;
	L.s = s;
	L.margin = 48.0f * s;

	L.coverS = Clampf(0.30f * H, 170.0f * s, 330.0f * s);
	const float coverCy = 0.335f * H;
	L.coverX = 0.46f * W - L.coverS * 0.5f;
	L.coverY = coverCy - L.coverS * 0.5f;
	L.discR = 0.46f * L.coverS;
	L.discCx = L.coverX + L.coverS + 0.12f * L.coverS;
	L.discCy = coverCy;

	const float titleRight = L.coverX - 36.0f * s;
	L.textBoxW = Clampf(titleRight - 0.12f * W, 180.0f * s, 420.0f * s);
	L.textLeft = titleRight - L.textBoxW;

	L.shelfBase = 0.87f * H;
	L.spineMax = Clampf(0.20f * H, 110.0f * s, 230.0f * s);
	L.liftPx = 24.0f * s;
	L.shelfL = 0.12f * W;
	L.shelfR = 0.88f * W;

	L.cardW = Clampf(0.27f * W, 300.0f * s, 380.0f * s);
	L.cardH = 128.0f * s;
	L.cardX = W - L.margin - L.cardW;
	const float cardBottom = shelfView_ ? (L.shelfBase - L.spineMax - L.liftPx - 14.0f * s) : (H - 28.0f * s);
	L.cardY = cardBottom - L.cardH;

	L.wallTop = 112.0f * s;
	L.wallBottom = (H - 28.0f * s) - L.cardH - 18.0f * s;

	// Lyrics open: the album + record and the shelf slide to the right half, the lyrics take the left
	// side, and the player moves to the bottom left. lyricsE_ (0..1) is the progress of that slide.
	const float te = lyricsE_;
	const float regionL = 0.50f * W, regionR = W - L.margin;
	const float lyrCoverX = (regionL + regionR) * 0.5f - 0.85f * L.coverS;
	const float dx = (lyrCoverX - L.coverX) * te;
	L.coverX += dx;
	L.discCx += dx;
	L.shelfL += (regionL - L.shelfL) * te;
	L.shelfR += ((W - 28.0f * s) - L.shelfR) * te;
	const float cardXL = 104.0f * s, cardYL = (H - 28.0f * s) - L.cardH;
	L.cardX += (cardXL - L.cardX) * te;
	L.cardY += (cardYL - L.cardY) * te;
	L.lyricsL = cardXL;
	L.lyricsR = std::max(L.lyricsL + 100.0f * s, lyrCoverX - 44.0f * s);
	L.lyricsT = 110.0f * s;
	L.lyricsB = cardYL - 22.0f * s;
}

// ---- main entry -------------------------------------------------------------

void PlayerUi::prefetchCovers()
{
	if (!covers_) return;
	const int cur = playlist_.currentIndex();
	if (cur == lastPrefetch_) return;
	lastPrefetch_ = cur;
	CoverImage img;
	// the worker takes the newest request first, so ask for current LAST
	const int order[3] = { nextIndex(-1), nextIndex(+1), cur };
	for (int i : order)
		if (const Track* t = playlist_.at(i))
			if (!t->filePath.empty()) covers_->get(t->filePath, img);
}

void PlayerUi::update()
{
	pollFolderLoad();
	if (!started_)
	{
		started_ = true;
		if (playlist_.size() > 0) playCurrent();
	}
	prefetchCovers();   // after the first song was opened, so the cover thread cannot get in its way

	// a song that could not be opened a moment ago: try again
	if (retryIndex_ >= 0 && std::chrono::steady_clock::now() >= retryAt_)
	{
		const int idx = retryIndex_;
		retryIndex_ = -1;
		if (playlist_.currentIndex() == idx) playCurrent();
	}
	updateAutoAdvance();
	player_.position(pos_);
	playingNow_ = player_.hasTrack() && player_.isPlaying() && !ended_;
}

void PlayerUi::draw()
{
	ImGuiIO& io = ImGui::GetIO();
	const float dt = std::min(io.DeltaTime, 0.1f);

	// Fall back to ImGui's own font for anything that was not loaded.
	UiFont* all[] = { &F_.body, &F_.bold, &F_.caption, &F_.mono, &F_.spine, &F_.clock, &F_.lyric,
					 &F_.title[0], &F_.title[1], &F_.title[2], &F_.title[3] };
	for (UiFont* f : all)
		if (!f->font)
		{
			f->font = ImGui::GetFont();
			f->size = ImGui::GetFontSize();
		}

	update();            // (harmless if it already ran this frame)
	handleShortcuts();   // may start/stop playback, so refresh the state below
	player_.position(pos_);
	playingNow_ = player_.hasTrack() && player_.isPlaying() && !ended_;

	// fade smoothly between the light and dark palette
	const float themeTarget = dark_ ? 1.0f : 0.0f;
	themeT_ += (themeTarget - themeT_) * std::min(1.0f, dt * 9.0f);
	if (std::fabs(themeTarget - themeT_) < 0.002f) themeT_ = themeTarget;
	P = BlendPalette(themeT_);

	// lyrics panel: slide in / out (only in the shelf view)
	const bool lyricsAllowed = lyricsOn_ && lyricsFn_ && shelfView_ && playlist_.size() > 0;
	if (lyricsAllowed) updateLyrics();
	// The panel is open only for a song that has lyrics. While the next song's lyrics are still being read it
	// stays as it is; a song without lyrics closes it (and it opens again by itself for the next one that has).
	const bool lyricsWanted = lyricsAllowed && (lyricsState_ == 2 || (lyricsState_ == 1 && lyricsT_ > 0.001f));
	if (lyricsAsked_ && lyricsAllowed && lyricsState_ >= 2)
	{
		if (lyricsState_ == 3) showToast("No lyrics in this song", false);
		lyricsAsked_ = false;
	}
	if (!lyricsOn_) lyricsAsked_ = false;
	{
		const float target = lyricsWanted ? 1.0f : 0.0f;
		const float step = dt / 0.45f;
		if (lyricsT_ < target) lyricsT_ = std::min(target, lyricsT_ + step);
		else if (lyricsT_ > target) lyricsT_ = std::max(target, lyricsT_ - step);
		lyricsE_ = lyricsT_ * lyricsT_ * (3.0f - 2.0f * lyricsT_);
	}

	computeLayout(io.DisplaySize.x, io.DisplaySize.y);

	ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
	ImGui::SetNextWindowSize(io.DisplaySize);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
	ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
	const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
		ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollWithMouse |
		ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoNav;
	ImGui::Begin("##player_root", nullptr, flags);
	ImDrawList* dl = ImGui::GetWindowDrawList();

	const Track* cur = playlist_.current();
	drawBackground(dl, cur);

	ImGui::BeginDisabled(menuOpen_);   // while the menu is open, nothing behind it reacts to the mouse

	if (playlist_.size() == 0)
	{
		const char* msg = loading_ ? "Looking for music..." : "No music found";
		PutTextCenter(dl, F_.title[1], L_.W * 0.5f, L_.H * 0.38f, P.ink, msg);
		if (!loading_)
			PutTextCenter(dl, F_.mono, L_.W * 0.5f, L_.H * 0.38f + F_.title[1].size + 12.0f * s_, P.muted,
				"USE THE MENU AT THE TOP LEFT TO CHOOSE A FOLDER");
	}
	else if (shelfView_)
	{
		if (cur) drawHero(dl, *cur, dt);
		drawShelf(dl, dt);
		if (lyricsE_ > 0.01f) drawLyrics(dl, cur, dt, Clampf((lyricsE_ - 0.35f) / 0.65f, 0.0f, 1.0f));
	}
	else if (openAlbum_ >= 0 && hasAlbums())
		drawAlbumDetail(dl, dt);
	else
		drawWall(dl, dt);

	drawTopBar(dl);
	drawThemeButton(dl);
	drawMiniPlayer(dl, cur);
	ImGui::EndDisabled();

	drawToast(dl);
	drawMenu(dl);   // last, so it sits on top

	ImGui::End();
	ImGui::PopStyleVar(3);

	snapScroll_ = false;
}

// ---- background & top bar ------------------------------------------------------

void PlayerUi::drawBackground(ImDrawList* dl, const Track* cur)
{
	const float W = L_.W, H = L_.H;
	const ImU32 top = P.bgTop;
	const ImU32 bottom = P.bgBottom;
	dl->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(W, H), top, top, bottom, bottom);

	// a soft glow behind the album, tinted with the cover colour
	if (cur && shelfView_)
	{
		const CoverColors cc = ColorsFor(covers_, *cur);
		const ImVec2 c(L_.discCx - L_.coverS * 0.35f, L_.discCy);
		for (int i = 0; i < 9; ++i)
			dl->AddCircleFilled(c, L_.coverS * (1.9f - 0.12f * i), Fade(cc.light, P.glow), 64);
	}
}

// Round button, bottom left: switches between the light and dark theme.
// Shows a sun while the theme is light and a moon while it is dark (they cross-fade).
void PlayerUi::drawThemeButton(ImDrawList* dl)
{
	const float s = s_;
	const float R = 20.0f * s;
	const ImVec2 c(L_.margin + R, L_.H - 26.0f * s - R);

	ImGui::SetCursorScreenPos(ImVec2(c.x - R, c.y - R));
	if (ImGui::InvisibleButton("##theme", ImVec2(2.0f * R, 2.0f * R))) dark_ = !dark_;
	const bool hov = ImGui::IsItemHovered();
	if (hov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);

	SoftShadow(dl, ImVec2(c.x - R, c.y - R), ImVec2(c.x + R, c.y + R), R, 10.0f * s, 0.20f, 4.0f * s);
	dl->AddCircleFilled(c, R, P.button, 40);
	dl->AddCircle(c, R, hov ? P.ink : Fade(P.ink, 0.18f), 40, 1.2f * s);

	const float t = themeT_;   // 0 = sun, 1 = moon
	const float ir = R * 0.42f;

	// sun (turns and shrinks away as the moon arrives)
	// the sun and the moon never show together: the sun leaves first, then the moon arrives
	if (t < 0.5f)
	{
		const float a = 1.0f - t * 2.0f;
		const ImU32 sun = Fade(IM_COL32(244, 168, 40, 255), a);
		const float k = 0.6f + 0.4f * a;
		const float spin = t * 2.4f;
		dl->AddCircleFilled(c, ir * 0.72f * k, sun, 24);
		for (int i = 0; i < 8; ++i)
		{
			const float ang = kPi * 0.25f * i + spin;
			const ImVec2 d(std::cos(ang), std::sin(ang));
			dl->AddLine(ImVec2(c.x + d.x * ir * 1.10f * k, c.y + d.y * ir * 1.10f * k),
				ImVec2(c.x + d.x * ir * 1.55f * k, c.y + d.y * ir * 1.55f * k), sun, 1.8f * s);
		}
	}
	// moon: a full disc with a second disc (in the button colour) cut out of it
	if (t > 0.5f)
	{
		const float m = (t - 0.5f) * 2.0f;
		const float k = 0.6f + 0.4f * m;
		const ImU32 moon = Fade(IM_COL32(214, 210, 246, 255), m);
		const float mr = ir * 1.25f * k;
		dl->AddCircleFilled(c, mr, moon, 32);
		dl->AddCircleFilled(ImVec2(c.x + mr * 0.50f, c.y - mr * 0.40f), mr * 0.82f, P.button, 32);
	}
}

// The dropdown under the three-dot button.
void PlayerUi::drawMenu(ImDrawList* dl)
{
	if (!menuOpen_) { menuT_ = 0.0f; return; }
	const float s = s_;
	const ImVec2 mouse = ImGui::GetIO().MousePos;
	menuT_ = std::min(1.0f, menuT_ + ImGui::GetIO().DeltaTime / 0.16f);
	const int vtxStart = dl->VtxBuffer.Size;   // everything below fades in and slides down a little

	const float r = 18.0f * s;
	const float w = 236.0f * s, pad = 6.0f * s, itemH = 44.0f * s;
	const float x = L_.margin, y = 26.0f * s + 2.0f * r + 8.0f * s;
	const float h = 3.0f * itemH + 2.0f * pad;   // three items

	SoftShadow(dl, ImVec2(x, y), ImVec2(x + w, y + h), 12.0f * s, 22.0f * s, 0.22f, 10.0f * s);
	dl->AddRectFilled(ImVec2(x, y), ImVec2(x + w, y + h), P.button, 12.0f * s);
	dl->AddRect(ImVec2(x, y), ImVec2(x + w, y + h), Fade(P.ink, 0.14f), 12.0f * s, 0, 1.0f);

	// item: Choose folder...
	const bool enabled = static_cast<bool>(loader_) && !loading_;   // one folder at a time
	const float ix = x + pad, iy = y + pad, iw = w - 2.0f * pad;
	ImGui::SetCursorScreenPos(ImVec2(ix, iy));
	ImGui::BeginDisabled(!enabled);
	const bool clicked = ImGui::InvisibleButton("##choosefolder", ImVec2(iw, itemH));
	ImGui::EndDisabled();
	const bool hov = enabled && InRect(mouse, ix, iy, ix + iw, iy + itemH);
	if (hov)
	{
		ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
		dl->AddRectFilled(ImVec2(ix, iy), ImVec2(ix + iw, iy + itemH), Fade(P.ink, 0.07f), 8.0f * s);
	}

	// little folder icon
	const ImU32 col = enabled ? P.ink : Fade(P.muted, 0.6f);
	const float fx = ix + 14.0f * s, fy = iy + itemH * 0.5f;
	dl->AddRectFilled(ImVec2(fx, fy - 8.0f * s), ImVec2(fx + 9.0f * s, fy - 3.0f * s), col, 2.0f * s);
	dl->AddRectFilled(ImVec2(fx, fy - 5.0f * s), ImVec2(fx + 21.0f * s, fy + 8.0f * s), col, 3.0f * s);
	PutText(dl, F_.bold, ImVec2(fx + 32.0f * s, fy - F_.bold.size * 0.5f), enabled ? P.ink : P.muted, "Choose folder...");

	// item: Close to tray: on / off  (click to change; the menu stays open)
	const float ty = iy + itemH;
	ImGui::SetCursorScreenPos(ImVec2(ix, ty));
	const bool trayClicked = ImGui::InvisibleButton("##traymode", ImVec2(iw, itemH));
	if (InRect(mouse, ix, ty, ix + iw, ty + itemH))
	{
		ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
		dl->AddRectFilled(ImVec2(ix, ty), ImVec2(ix + iw, ty + itemH), Fade(P.ink, 0.07f), 8.0f * s);
	}
	{
		// little tray icon: a screen with a small square in its corner
		const float cx = ix + 14.0f * s, cy = ty + itemH * 0.5f;
		dl->AddRect(ImVec2(cx, cy - 8.0f * s), ImVec2(cx + 21.0f * s, cy + 8.0f * s), P.ink, 3.0f * s, 0, 1.6f * s);
		dl->AddRectFilled(ImVec2(cx + 13.0f * s, cy + 2.0f * s), ImVec2(cx + 19.0f * s, cy + 6.0f * s), P.ink, 1.0f * s);
		const char* label = trayMode_ == 1 ? "Close to tray: on" : "Close to tray: off";
		PutText(dl, F_.bold, ImVec2(cx + 32.0f * s, cy - F_.bold.size * 0.5f), P.ink, label);
	}

	// item: Full screen  (F11)
	const float fy2 = iy + 2.0f * itemH;
	ImGui::SetCursorScreenPos(ImVec2(ix, fy2));
	const bool fsClicked = ImGui::InvisibleButton("##fullscreen", ImVec2(iw, itemH));
	if (InRect(mouse, ix, fy2, ix + iw, fy2 + itemH))
	{
		ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
		dl->AddRectFilled(ImVec2(ix, fy2), ImVec2(ix + iw, fy2 + itemH), Fade(P.ink, 0.07f), 8.0f * s);
	}
	{
		// little full screen icon: four corners
		const float cx = ix + 14.0f * s, cy = fy2 + itemH * 0.5f;
		const float x0 = cx, x1 = cx + 21.0f * s, y0 = cy - 8.0f * s, y1 = cy + 8.0f * s, a = 6.0f * s, lw = 1.6f * s;
		dl->AddLine(ImVec2(x0, y0 + a), ImVec2(x0, y0), P.ink, lw); dl->AddLine(ImVec2(x0, y0), ImVec2(x0 + a, y0), P.ink, lw);
		dl->AddLine(ImVec2(x1 - a, y0), ImVec2(x1, y0), P.ink, lw); dl->AddLine(ImVec2(x1, y0), ImVec2(x1, y0 + a), P.ink, lw);
		dl->AddLine(ImVec2(x0, y1 - a), ImVec2(x0, y1), P.ink, lw); dl->AddLine(ImVec2(x0, y1), ImVec2(x0 + a, y1), P.ink, lw);
		dl->AddLine(ImVec2(x1 - a, y1), ImVec2(x1, y1), P.ink, lw); dl->AddLine(ImVec2(x1, y1), ImVec2(x1, y1 - a), P.ink, lw);
		PutText(dl, F_.bold, ImVec2(cx + 32.0f * s, cy - F_.bold.size * 0.5f), P.ink, fullscreen_ ? "Exit full screen" : "Full screen");
		PutTextRight(dl, F_.mono, ix + iw - 10.0f * s, cy - F_.mono.size * 0.5f, P.muted, "F11");
	}

	if (clicked)
	{
		menuOpen_ = false;
		folderRequested_ = true;
	}
	else if (fsClicked)
	{
		menuOpen_ = false;
		fullscreenToggle_ = true;
	}
	else if (trayClicked)
	{
		trayMode_ = trayMode_ == 1 ? 0 : 1;
		showToast(trayMode_ == 1 ? "Close button hides to tray" : "Close button quits Screech", false);
	}
	// a click anywhere else closes the menu (the click on the button itself toggles it)
	else if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) &&
		!InRect(mouse, x, y, x + w, y + h) &&
		!InRect(mouse, L_.margin, 26.0f * s, L_.margin + 2.0f * r, 26.0f * s + 2.0f * r))
		menuOpen_ = false;

	if (menuT_ < 1.0f)
	{
		const float m = 1.0f - (1.0f - menuT_) * (1.0f - menuT_);
		FadeVertices(dl, vtxStart, m, (m - 1.0f) * 8.0f * s);
	}
}

// After the user picked a folder: ask the back end to load it, then start over with the new library.
void PlayerUi::folderChosen(const std::filesystem::path& folder)
{
	if (!loader_ || folder.empty() || loading_) return;
	loading_ = true;
	loadScanned_ = 0;
	loader_.start(folder);   // returns at once; pollFolderLoad() picks up the result
}

// Called every pass of the main loop (from update()). While the scan runs, the old library stays in
// place and keeps playing; when it is done the new one is already swapped in.
void PlayerUi::pollFolderLoad()
{
	if (!loading_) return;
	int scanned = 0;
	const int count = loader_.poll(scanned);
	if (count == -2)
	{
		loadScanned_ = scanned;
		return;
	}
	loading_ = false;
	if (count < 0)
	{
		showToast("Could not read that folder");   // nothing changed: the old library stays
		return;
	}

	libraryChanged();      // forget the old queue, album page and scroll position
	playlist_.select(0);
	started_ = false;      // update() starts the first song of the new library
	ended_ = false;
	if (count == 0)
	{
		player_.pause();
		curLen_ = 0.0f;   // so the seek bar does not keep the old song's progress
		showToast("No songs found in that folder");
	}
	else
		showToast(std::to_string(count) + (count == 1 ? " song loaded" : " songs loaded"), false);
}

void PlayerUi::drawTopBar(ImDrawList* dl)
{
	const float s = s_;
	const float y = 26.0f * s;
	const float margin = L_.margin;

	// left: round menu button (three vertical dots) + name + track count
	const float r = 18.0f * s;
	const ImVec2 ac(margin + r, y + r);
	ImGui::SetCursorScreenPos(ImVec2(ac.x - r, ac.y - r));
	if (ImGui::InvisibleButton("##menu", ImVec2(2.0f * r, 2.0f * r))) menuOpen_ = !menuOpen_;
	const bool menuHov = ImGui::IsItemHovered();
	if (menuHov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
	// just three dots, no circle behind them (a little lighter when idle, full strength on hover or while open)
	const ImU32 dotCol = (menuHov || menuOpen_) ? P.ink : Fade(P.ink, 0.72f);
	for (int k = -1; k <= 1; ++k)
		dl->AddCircleFilled(ImVec2(ac.x, ac.y + k * 6.5f * s), 2.6f * s, dotCol, 12);
	float nameX = margin + 2.0f * r + 12.0f * s;
	{
		// the logo, between the dots and the name
		CoverImage logo;
		if (covers_ && covers_->logo(logo))
		{
			const float lg = 34.0f * s;
			const float lx = margin + 2.0f * r + 8.0f * s, ly = y + r - lg * 0.5f;
			dl->AddImage((ImTextureID)(intptr_t)logo.texture, ImVec2(lx, ly), ImVec2(lx + lg, ly + lg), ImVec2(logo.u0, logo.v0), ImVec2(logo.u1, logo.v1));
			nameX = lx + lg + 10.0f * s;
		}
	}
	PutText(dl, F_.bold, ImVec2(nameX, y + 1.0f * s), P.ink, "Screech");
	char count[64];
	if (searchActive_)
		std::snprintf(count, sizeof count, "%d OF %s", static_cast<int>(hitTracks_.size()), TrackCount(playlist_.size()).c_str());
	else if (hasAlbums())
		std::snprintf(count, sizeof count, "%d %s \xC2\xB7 %s", static_cast<int>(albums_->size()),
			albums_->size() == 1 ? "ALBUM" : "ALBUMS", TrackCount(playlist_.size()).c_str());
	else
		std::snprintf(count, sizeof count, "%s", TrackCount(playlist_.size()).c_str());
	PutText(dl, F_.mono, ImVec2(nameX, y + 21.0f * s), P.muted, count);

	// centre: Wall | Shelf toggle
	const char* labels[2] = { "WALL", "SHELF" };
	const float segH = 28.0f * s;
	const float segW0 = TextW(F_.mono, labels[0]) + 30.0f * s;
	const float segW1 = TextW(F_.mono, labels[1]) + 30.0f * s;
	const float x0 = L_.W * 0.5f - (segW0 + segW1) * 0.5f;
	const float y0 = y + 4.0f * s;
	for (int i = 0; i < 2; ++i)
	{
		const float sx = i == 0 ? x0 : x0 + segW0;
		const float sw = i == 0 ? segW0 : segW1;
		const bool selected = (i == 1) == shelfView_;

		ImGui::SetCursorScreenPos(ImVec2(sx, y0));
		ImGui::PushID(i);
		if (ImGui::InvisibleButton("##view", ImVec2(sw, segH)))
		{
			shelfView_ = (i == 1);
			snapScroll_ = true;
			lastShelfIndex_ = lastWallIndex_ = -2;
		}
		ImGui::PopID();
		const bool hov = ImGui::IsItemHovered();
		if (hov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);

		if (selected)
			dl->AddRectFilled(ImVec2(sx, y0), ImVec2(sx + sw, y0 + segH), P.ink);
		else if (hov)
			dl->AddRectFilled(ImVec2(sx, y0), ImVec2(sx + sw, y0 + segH), Fade(P.ink, 0.06f));
		PutTextCenter(dl, F_.mono, sx + sw * 0.5f, y0 + (segH - F_.mono.size) * 0.5f, selected ? P.onInk : P.ink, labels[i]);
	}
	dl->AddRect(ImVec2(x0, y0), ImVec2(x0 + segW0 + segW1, y0 + segH), P.ink, 0.0f, 0, 1.0f);

	// right: date and time (this is where the weather used to be)
	std::tm tmv{};
	char hhmm[16] = "--:--";
	char date[64] = "";
	if (LocalTime(tmv))
	{
		std::strftime(hhmm, sizeof hhmm, "%H:%M", &tmv);
		std::strftime(date, sizeof date, "%A %d %B", &tmv);
	}
	const float rx = L_.W - margin;
	PutTextRight(dl, F_.clock, rx, y - 3.0f * s, P.ink, hhmm);
	PutTextRight(dl, F_.mono, rx, y + F_.clock.size - 1.0f * s, P.muted, UpperAscii(date).c_str());

	// search: just left of the clock, in line with the Wall | Shelf toggle
	const std::string dateUp = UpperAscii(date);
	const float clockW = std::max(TextW(F_.clock, hhmm), TextW(F_.mono, dateUp.c_str()));
	drawSearch(dl, rx - clockW - 22.0f * s, x0 + segW0 + segW1 + 22.0f * s, y0);
}

// ---- cover art -----------------------------------------------------------------

// Draws the real cover art if the file has it. Otherwise (or while it is still loading) the track gets
// a generated cover: colours and motif come from its title/artist/album, so it is always the same one.
void PlayerUi::drawCover(ImDrawList* dl, ImVec2 p, float size, const Track& t, bool withLabels) const
{
	const float s = s_;
	const ImVec2 q(p.x + size, p.y + size);

	CoverImage img;
	if (covers_ && !t.filePath.empty() && covers_->get(t.filePath, img))
	{
		dl->AddImage((ImTextureID)(intptr_t)img.texture, p, q, ImVec2(img.u0, img.v0), ImVec2(img.u1, img.v1));
		dl->AddRect(p, q, IM_COL32(0, 0, 0, 40), 0.0f, 0, 1.0f);
		return;
	}

	// real cover is still being decoded: a quiet blank tile, not the generated art (that made it flash)
	if (covers_ && !t.filePath.empty() && !covers_->failed(t.filePath))
	{
		dl->AddRectFilled(p, q, Fade(P.ink, 0.08f));
		dl->AddRect(p, q, Fade(P.ink, 0.10f), 0.0f, 0, 1.0f);
		return;
	}

	const uint32_t h = TrackKey(t);
	const CoverColors cc = CoverPalette(h);

	const ImU32 mid = Mix(cc.dark, cc.light, 0.5f);
	dl->AddRectFilledMultiColor(p, q, cc.dark, mid, cc.light, mid);

	dl->PushClipRect(p, q, true);
	const int motif = static_cast<int>((h >> 20) % 3);
	if (motif == 0)  // glowing doorway
	{
		const float dw = 0.24f * size, dh = 0.42f * size;
		const ImVec2 a(p.x + size * 0.5f - dw * 0.5f, p.y + size * 0.27f);
		const ImVec2 b(a.x + dw, a.y + dh);
		for (int k = 5; k >= 1; --k)
			dl->AddRect(ImVec2(a.x - 2.0f * s * k, a.y - 2.0f * s * k), ImVec2(b.x + 2.0f * s * k, b.y + 2.0f * s * k),
				Fade(cc.glow, 0.05f * (6 - k)), 3.0f * k, 0, 2.0f * s);
		dl->AddRect(a, b, cc.glow, 0.0f, 0, std::max(1.5f, 0.012f * size));
		dl->AddRectFilledMultiColor(ImVec2(a.x, b.y + 3.0f * s), ImVec2(b.x, b.y + 0.30f * size), Fade(cc.glow, 0.30f),
			Fade(cc.glow, 0.30f), Fade(cc.glow, 0.0f), Fade(cc.glow, 0.0f));
		dl->AddRectFilled(ImVec2(p.x, p.y + size * 0.60f), q, IM_COL32(0, 0, 20, 46));
	}
	else if (motif == 1)  // sun over water
	{
		const ImVec2 c(p.x + size * 0.5f, p.y + size * 0.40f);
		for (int k = 4; k >= 1; --k) dl->AddCircleFilled(c, size * (0.17f + 0.04f * k), Fade(cc.glow, 0.05f), 48);
		dl->AddCircleFilled(c, size * 0.17f, Fade(cc.glow, 0.95f), 48);
		dl->AddRectFilled(ImVec2(p.x, p.y + size * 0.58f), q, IM_COL32(0, 0, 20, 60));
		for (int k = 0; k < 5; ++k)
		{
			const float yy = p.y + size * (0.62f + 0.065f * k);
			const float half = size * (0.22f - 0.03f * k);
			dl->AddLine(ImVec2(c.x - half, yy), ImVec2(c.x + half, yy), Fade(cc.glow, 0.55f - 0.09f * k), std::max(1.0f, 0.008f * size));
		}
	}
	else  // diagonal bands
	{
		for (int k = -2; k < 8; ++k)
		{
			const float x = p.x + size * 0.17f * k;
			dl->AddLine(ImVec2(x, q.y + 4.0f), ImVec2(x + size, p.y - 4.0f), Fade(cc.glow, 0.11f), 0.07f * size);
		}
		dl->AddCircleFilled(ImVec2(p.x + size * 0.72f, p.y + size * 0.30f), size * 0.11f, Fade(cc.glow, 0.85f), 40);
	}
	dl->PopClipRect();

	dl->AddRect(p, q, IM_COL32(255, 255, 255, 36), 0.0f, 0, 1.0f);

	if (withLabels)
	{
		const float pad = 10.0f * s;
		const float maxW = size - 2.0f * pad;
		const std::string artist = UpperAscii(t.artist.empty() ? std::string("UNKNOWN") : t.artist);
		PutText(dl, F_.mono, ImVec2(p.x + pad, p.y + pad), Fade(kWhite, 0.80f), Fit(F_.mono, artist, maxW).c_str());
		const std::string title = Fit(F_.mono, UpperAscii(t.title), maxW);
		PutTextRight(dl, F_.mono, q.x - pad, q.y - pad - F_.mono.size, Fade(kWhite, 0.80f), title.c_str());
	}
}

// ---- hero: album + vinyl + title ---------------------------------------------------

void PlayerUi::drawHero(ImDrawList* dl, const Track& t, float dt)
{
	const float s = s_;
	const CoverColors cc = ColorsFor(covers_, t);

	// spin up / slow down smoothly
	const float targetSpeed = playingNow_ ? 1.0f : 0.0f;
	vinylSpeed_ += (targetSpeed - vinylSpeed_) * std::min(1.0f, dt * 2.5f);
	vinylAngle_ = std::fmod(vinylAngle_ + vinylSpeed_ * dt * 2.4f, 2.0f * kPi);
	arm_ += (targetSpeed - arm_) * std::min(1.0f, dt * 3.0f);

	// a new song: the record slides out from behind the album, the album settles, the text fades in
	const long long key = static_cast<long long>(TrackKey(t));
	if (key != heroKey_)
	{
		heroKey_ = key;
		heroAnim_ = 0.0f;
	}
	heroAnim_ = std::min(1.0f, heroAnim_ + dt / 0.55f);
	const float e = 1.0f - (1.0f - heroAnim_) * (1.0f - heroAnim_) * (1.0f - heroAnim_);   // eases out

	const float R = L_.discR;
	const ImVec2 c(L_.discCx - (1.0f - e) * R * 0.55f, L_.discCy);

	// the record
	dl->AddCircleFilled(c, R, IM_COL32(17, 17, 21, 255), 96);
	for (float r = R * 0.36f; r < R * 0.96f; r += R * 0.05f) dl->AddCircle(c, r, IM_COL32(255, 255, 255, 13), 72, 1.0f);
	for (int half = 0; half < 2; ++half)  // two light reflections that travel round as it spins
	{
		const float a0 = vinylAngle_ + half * kPi;
		for (int j = 0; j < 6; ++j)
		{
			dl->PathArcTo(c, R * (0.42f + 0.09f * j), a0 - 0.55f, a0 + 0.55f, 24);
			dl->PathStroke(IM_COL32(255, 255, 255, 46 - 5 * j), 0, 1.6f * s);
		}
	}
	dl->AddCircle(c, R, IM_COL32(255, 255, 255, 40), 96, 1.0f);
	dl->AddCircleFilled(c, R * 0.30f, cc.light, 48);                          // label
	dl->AddCircle(c, R * 0.30f, Fade(kWhite, 0.35f), 48, 1.2f * s);
	dl->AddCircleFilled(ImVec2(c.x + std::cos(vinylAngle_) * R * 0.19f, c.y + std::sin(vinylAngle_) * R * 0.19f), R * 0.035f,
		Fade(kWhite, 0.9f), 16);                               // a mark so you can see it turning
	dl->AddCircleFilled(c, R * 0.04f, P.bgTop, 16);      // spindle hole

	// tonearm: swings onto the record while it plays
	const ImVec2 head(c.x + R * 1.17f, c.y - R * 0.86f);
	const ImVec2 rest(c.x + R * 1.00f, c.y - R * 0.66f);
	const ImVec2 play(c.x + R * 0.66f, c.y - R * 0.26f);
	const ImVec2 tip(Lerp(rest.x, play.x, arm_), Lerp(rest.y, play.y, arm_));
	dl->AddLine(head, tip, P.arm, 2.4f * s);
	dl->AddCircleFilled(head, R * 0.075f, P.ink, 24);
	dl->AddCircleFilled(tip, 3.2f * s, P.ink, 12);

	// the sleeve
	const ImVec2 cp0(L_.coverX, L_.coverY);
	const float coverS = L_.coverS * (0.95f + 0.05f * e);                       // settles to full size
	const ImVec2 cp(cp0.x + (L_.coverS - coverS) * 0.5f, cp0.y + (L_.coverS - coverS) * 0.5f);
	SoftShadow(dl, cp, ImVec2(cp.x + coverS, cp.y + coverS), 2.0f * s, 26.0f * s, 0.20f * e, 12.0f * s);
	drawCover(dl, cp, coverS, t, true);

	// click the album to play / pause
	ImGui::SetCursorScreenPos(cp0);
	if (ImGui::InvisibleButton("##hero_toggle", ImVec2(L_.discCx + R - L_.coverX, L_.coverS))) togglePlay();
	if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);

	{
		const float a = (1.0f - Clampf(lyricsE_ * 2.5f, 0.0f, 1.0f)) * Clampf((heroAnim_ - 0.25f) / 0.6f, 0.0f, 1.0f);   // gives way to the lyrics; fades in for a new song
		if (a > 0.01f) drawHeroText(dl, t, a);
	}
}

void PlayerUi::drawHeroText(ImDrawList* dl, const Track& t, float alpha)
{
	const float s = s_;
	const float x = L_.textLeft;
	const float boxW = L_.textBoxW;
	float y = L_.coverY + L_.coverS - 6.0f * s;

	PutText(dl, F_.mono, ImVec2(x, y), Fade(P.muted, alpha),
		Fit(F_.mono, UpperAscii(t.artist.empty() ? std::string("UNKNOWN ARTIST") : t.artist), boxW).c_str());
	y += F_.mono.size + 10.0f * s;

	const float metaH = F_.mono.size + 12.0f * s;
	const float maxBottom = (shelfView_ ? (L_.shelfBase - L_.spineMax - L_.liftPx - 10.0f * s) : (L_.H - 60.0f * s)) - metaH;

	// pick the biggest heading that fits in at most two lines without touching the shelf
	const std::string title = UpperAscii(t.title);
	std::vector<std::string> lines;
	const UiFont* f = &F_.title[3];
	for (int k = 0; k < 4; ++k)
	{
		bool fits = false;
		std::vector<std::string> trial = WrapLines(F_.title[k], title, boxW, 2, fits);
		const float h = static_cast<float>(trial.size()) * F_.title[k].size;
		f = &F_.title[k];
		lines = trial;
		if (fits && y + h <= maxBottom) break;
	}
	for (const std::string& line : lines)
	{
		PutText(dl, *f, ImVec2(x, y), Fade(P.ink, alpha), line.c_str());
		y += f->size * 1.0f;
	}

	y += 8.0f * s;
	std::string meta;
	if (!t.album.empty()) meta += UpperAscii(t.album) + kDot;
	meta += FormatTime(curLen_ > 0.0f ? curLen_ : t.duration);
	const std::string ext = ExtLabel(t);
	if (!ext.empty()) meta += kDot + ext;
	PutText(dl, F_.mono, ImVec2(x, y), Fade(P.muted, alpha), Fit(F_.mono, meta, boxW).c_str());
}

// ---- shelf -------------------------------------------------------------------------

void PlayerUi::drawShelf(ImDrawList* dl, float dt)
{
	const float s = s_;
	const ImGuiIO& io = ImGui::GetIO();
	// which tracks are on the shelf: the album being played, or everything
	std::vector<int>& items = shelfItems_;
	items.clear();
	if (!queue_.empty())
	{
		for (int id : queue_)
			if (!searchActive_ || (id >= 0 && id < static_cast<int>(hitFlag_.size()) && hitFlag_[id])) items.push_back(id);
	}
	else if (searchActive_)
		items = hitTracks_;
	else
	{
		items.resize(playlist_.size());
		for (int i = 0; i < static_cast<int>(items.size()); ++i) items[i] = i;
	}
	const int n = static_cast<int>(items.size());
	if (n == 0 && searchActive_)
	{
		// on the empty shelf, not over the cover
		const float cx = (L_.shelfL + L_.shelfR) * 0.5f;
		const std::string q = Fit(F_.mono, "FOR \"" + std::string(searchBuf_) + "\"", L_.shelfR - L_.shelfL);
		PutTextCenter(dl, F_.bold, cx, L_.shelfBase - 44.0f * s, P.ink, "No matches");
		PutTextCenter(dl, F_.mono, cx, L_.shelfBase - 44.0f * s + F_.bold.size + 6.0f * s, P.muted, q.c_str());
		return;
	}
	int cur = -1;   // position of the playing track on the shelf
	for (int i = 0; i < n; ++i)
		if (items[i] == playlist_.currentIndex()) { cur = i; break; }
	const float areaL = L_.shelfL, areaR = L_.shelfR, base = L_.shelfBase;
	const float areaW = areaR - areaL;
	const float gap = 3.0f * s;

	// the ledge
	const float ledgeL = areaL - 28.0f * s, ledgeR = areaR + 28.0f * s;
	dl->AddRectFilledMultiColor(ImVec2(ledgeL, base + 10.0f * s), ImVec2(ledgeR, base + 30.0f * s), P.ledgeShade,
		P.ledgeShade, Fade(P.ledgeShade, 0.0f), Fade(P.ledgeShade, 0.0f));
	dl->AddRectFilled(ImVec2(ledgeL, base), ImVec2(ledgeR, base + 10.0f * s), P.ledge, 2.0f * s);
	dl->AddLine(ImVec2(ledgeL, base), ImVec2(ledgeR, base), P.ledgeEdge, 1.5f * s);

	// while an album is queued: a small chip below the shelf to go back to all songs
	if (!queue_.empty() && albums_ && queueAlbum_ >= 0 && queueAlbum_ < static_cast<int>(albums_->size()))
	{
		const Album& a = (*albums_)[queueAlbum_];
		const std::string label = Fit(F_.mono, std::string("ALBUM") + kDot + UpperAscii(a.title.empty() ? "Unknown album" : a.title), 340.0f * s);
		const float padX = 14.0f * s, h = 24.0f * s;
		const float w = TextW(F_.mono, label.c_str()) + 2.0f * padX + 18.0f * s;
		const float px = ledgeL, py = base + 40.0f * s;
		ImGui::SetCursorScreenPos(ImVec2(px, py));
		const bool clicked = ImGui::InvisibleButton("##clearqueue", ImVec2(w, h));
		const bool hov = ImGui::IsItemHovered();
		if (hov) { ImGui::SetMouseCursor(ImGuiMouseCursor_Hand); }
		dl->AddRectFilled(ImVec2(px, py), ImVec2(px + w, py + h), Fade(P.ink, hov ? 0.12f : 0.07f), h * 0.5f);
		dl->AddRect(ImVec2(px, py), ImVec2(px + w, py + h), Fade(P.ink, 0.20f), h * 0.5f, 0, 1.0f);
		PutText(dl, F_.mono, ImVec2(px + padX, py + (h - F_.mono.size) * 0.5f), P.ink, label.c_str());
		const float cx = px + w - padX - 2.0f * s, cy = py + h * 0.5f, k = 3.5f * s;
		dl->AddLine(ImVec2(cx - k, cy - k), ImVec2(cx + k, cy + k), P.ink, 1.4f * s);
		dl->AddLine(ImVec2(cx - k, cy + k), ImVec2(cx + k, cy - k), P.ink, 1.4f * s);
		if (clicked) clearQueue();   // this frame still draws from the list copied above
	}

	if (n <= 0) return;
	if (static_cast<int>(lift_.size()) != n) lift_.assign(n, 0.0f);
	xs_.resize(n);
	ws_.resize(n);
	hs_.resize(n);
	keys_.resize(n);

	// pass 1: size and position of every spine (width and height come from the track, so they look like different books)
	float x = 0.0f;
	for (int i = 0; i < n; ++i)
	{
		const Track* t = playlist_.at(items[i]);
		const uint32_t k = t ? TrackKey(*t) : 0u;
		keys_[i] = k;
		ws_[i] = (20.0f + static_cast<float>(k % 7)) * s;
		hs_[i] = L_.spineMax * (0.80f + 0.20f * static_cast<float>((k >> 8) % 100) / 100.0f);
		xs_[i] = x;
		x += ws_[i] + gap;
	}
	const float contentW = std::max(0.0f, x - gap);
	const float maxScroll = std::max(0.0f, contentW - areaW);

	// keep the playing spine in view
	if (lastShelfIndex_ != cur)
	{
		lastShelfIndex_ = cur;
		if (cur >= 0) shelfTarget_ = xs_[cur] + ws_[cur] * 0.5f - areaW * 0.5f;
	}
	const ImVec2 mouse = io.MousePos;
	const bool overShelf = InRect(mouse, ledgeL, base - L_.spineMax - L_.liftPx - 10.0f * s, ledgeR, base + 24.0f * s);
	if (overShelf && windowHot()) shelfTarget_ -= (io.MouseWheel + io.MouseWheelH) * 90.0f * s;
	shelfTarget_ = Clampf(shelfTarget_, 0.0f, maxScroll);
	shelfScroll_ = snapScroll_ ? shelfTarget_ : shelfScroll_ + (shelfTarget_ - shelfScroll_) * std::min(1.0f, dt * 10.0f);
	shelfScroll_ = Clampf(shelfScroll_, 0.0f, maxScroll);
	const float offset = contentW < areaW ? (areaW - contentW) * 0.5f : -shelfScroll_;

	// which spine is under the mouse?
	int hover = -1;
	if (windowHot())
		for (int i = 0; i < n; ++i)
		{
			const float x0 = areaL + offset + xs_[i];
			if (x0 + ws_[i] < areaL || x0 > areaR) continue;
			const float top = base - hs_[i] - lift_[i] * L_.liftPx;   // includes the gap, so a floating spine doesn't flicker
			if (InRect(mouse, x0, top, x0 + ws_[i], base) && InRect(mouse, areaL, 0.0f, areaR, base)) hover = i;
		}

	// pass 2: animate and draw
	const float fadeW = 44.0f * s;
	const float leftK = Clamp01(shelfScroll_ / (2.0f * s));
	const float rightK = Clamp01((maxScroll - shelfScroll_) / (2.0f * s));
	for (int i = 0; i < n; ++i)
	{
		const float target = i == cur ? 1.0f : (i == hover ? 0.38f : 0.0f);
		lift_[i] += (target - lift_[i]) * std::min(1.0f, dt * 14.0f);

		const float x0 = areaL + offset + xs_[i];
		const float x1 = x0 + ws_[i];
		if (x1 < areaL || x0 > areaR) continue;

		const float cx = (x0 + x1) * 0.5f;
		const float edgeL = Clamp01((cx - areaL) / fadeW);
		const float edgeR = Clamp01((areaR - cx) / fadeW);
		const float fade = Lerp(1.0f, edgeL, leftK) * Lerp(1.0f, edgeR, rightK);
		if (fade <= 0.01f) continue;

		const Track* t = playlist_.at(items[i]);
		if (!t) continue;
		const float rise = lift_[i] * L_.liftPx;
		const float bottom = base - rise;            // the whole spine floats up, leaving a gap above the shelf
		const float top = bottom - hs_[i];
		const ImU32 body = i == cur ? P.ink : kSpinePalette[keys_[i] % kSpinePaletteSize];
		const ImU32 ink = Luma(body) > 0.6f ? Fade(kInkDark, 0.88f * fade) : Fade(kWhite, 0.95f * fade);

		if (rise > 0.5f * s)   // soft shadow on the shelf under a lifted spine
			dl->AddRectFilled(ImVec2(x0 + 2.0f * s, base - 3.0f * s), ImVec2(x1 - 2.0f * s, base), Fade(kInkDark, 0.10f * fade * Clamp01(rise / (8.0f * s))), 2.0f * s);
		dl->AddRectFilled(ImVec2(x0, top), ImVec2(x1, bottom), Fade(body, fade), 2.0f * s, ImDrawFlags_RoundCornersTop | ImDrawFlags_RoundCornersBottom);
		dl->AddRectFilled(ImVec2(x0, top), ImVec2(x0 + 2.0f * s, bottom), Fade(kWhite, 0.16f * fade));
		dl->AddRectFilled(ImVec2(x1 - 2.0f * s, top), ImVec2(x1, bottom), Fade(kInkDark, 0.10f * fade));
		dl->AddCircle(ImVec2(cx, bottom - 12.0f * s), 4.2f * s, Fade(ink, 0.75f), 16, 1.2f * s);

		const float textRoom = (bottom - top) - 26.0f * s - 10.0f * s;
		const std::string label = Fit(F_.spine, UpperAscii(t->title), textRoom);
		VerticalText(dl, F_.spine, ImVec2(cx - F_.spine.size * 0.5f, bottom - 26.0f * s), ink, label.c_str());
	}

	if (hover >= 0)
	{
		ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
		if (ImGui::IsMouseClicked(ImGuiMouseButton_Left))
		{
			if (hover == cur)
				togglePlay();
			else
				playIndex(items[hover]);
		}
	}
}

// ---- albums: cover, switch, grid, album page ---------------------------------------------

// Cover for a whole album: the real art of the first track that has any (asked one track at a
// time), otherwise a generated cover named after the album.
void PlayerUi::drawAlbumCover(ImDrawList* dl, ImVec2 p, float size, const Album& a, bool withLabels) const
{
	Track proxy;
	proxy.title = a.title.empty() ? std::string("Unknown album") : a.title;
	proxy.artist = a.artist;
	proxy.album = proxy.title;

	int looked = 0;
	for (int id : a.trackIds)
	{
		if (looked++ >= 4) break;
		const Track* t = playlist_.at(id);
		if (!t || !covers_) continue;
		CoverImage img;
		if (covers_->get(t->filePath, img)) { proxy.filePath = t->filePath; break; }
		if (!covers_->failed(t->filePath)) break;   // still loading: wait for this one before asking for the next
	}
	drawCover(dl, p, size, proxy, withLabels);
}

// "ALBUMS | SONGS" switch above the wall grid.
void PlayerUi::drawWallHeader(ImDrawList* dl, float gridLeft, bool albumMode)
{
	const float s = s_;
	const char* labels[2] = { "ALBUMS", "SONGS" };
	const float segH = 24.0f * s;
	const float w0 = TextW(F_.mono, labels[0]) + 26.0f * s, w1 = TextW(F_.mono, labels[1]) + 26.0f * s;
	const float y = L_.wallTop - 38.0f * s;
	for (int i = 0; i < 2; ++i)
	{
		const float sx = gridLeft + (i == 0 ? 0.0f : w0);
		const float sw = i == 0 ? w0 : w1;
		const bool selected = (i == 0) == albumMode;
		ImGui::SetCursorScreenPos(ImVec2(sx, y));
		ImGui::PushID(i);
		if (ImGui::InvisibleButton("##wallmode", ImVec2(sw, segH)) && !selected)
		{
			wallAlbums_ = (i == 0);
			wallTarget_ = wallScroll_ = 0.0f;
			snapScroll_ = true;
			lastWallIndex_ = -2;
		}
		ImGui::PopID();
		const bool hov = ImGui::IsItemHovered();
		if (hov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
		if (selected)
			dl->AddRectFilled(ImVec2(sx, y), ImVec2(sx + sw, y + segH), P.ink);
		else if (hov)
			dl->AddRectFilled(ImVec2(sx, y), ImVec2(sx + sw, y + segH), Fade(P.ink, 0.06f));
		PutTextCenter(dl, F_.mono, sx + sw * 0.5f, y + (segH - F_.mono.size) * 0.5f, selected ? P.onInk : P.ink, labels[i]);
	}
	dl->AddRect(ImVec2(gridLeft, y), ImVec2(gridLeft + w0 + w1, y + segH), P.ink, 0.0f, 0, 1.0f);
}

// ---- wall (grid of covers) ----------------------------------------------------------

void PlayerUi::drawWall(ImDrawList* dl, float dt)
{
	const float s = s_;
	const ImGuiIO& io = ImGui::GetIO();
	const bool albumMode = hasAlbums() && wallAlbums_;
	// what the wall shows: everything, or only what the search found (items hold track / album numbers)
	std::vector<int>& items = wallItems_;
	if (searchActive_)
		items = albumMode ? hitAlbums_ : hitTracks_;
	else
	{
		items.resize(albumMode ? albums_->size() : static_cast<size_t>(std::max(0, playlist_.size())));
		for (int i = 0; i < static_cast<int>(items.size()); ++i) items[i] = i;
	}
	const int n = static_cast<int>(items.size());
	const int curReal = albumMode ? queueAlbum_ : playlist_.currentIndex();
	int cur = -1;   // position of the playing song / album among the items
	for (int k = 0; k < n; ++k)
		if (items[k] == curReal) { cur = k; break; }

	const float x0 = L_.margin, x1 = L_.W - L_.margin;
	const float y0 = L_.wallTop, y1 = L_.wallBottom;
	const float tile = Clampf(L_.W * 0.12f, 120.0f * s, 190.0f * s);
	const float gapX = 26.0f * s;
	const float rowH = tile + (albumMode ? 66.0f : 52.0f) * s + 14.0f * s;
	const int cols = std::max(1, static_cast<int>((x1 - x0 + gapX) / (tile + gapX)));
	const float gridW = cols * tile + (cols - 1) * gapX;
	const float gx = x0 + (x1 - x0 - gridW) * 0.5f;
	const int rows = (n + cols - 1) / cols;
	const float viewH = y1 - y0;
	const float maxScroll = std::max(0.0f, rows * rowH - viewH);

	if (hasAlbums()) drawWallHeader(dl, gx, albumMode);

	if (n == 0 && searchActive_)
	{
		PutTextCenter(dl, F_.title[1], L_.W * 0.5f, L_.H * 0.36f, P.ink, "No matches");
		const std::string q = Fit(F_.mono, "FOR \"" + std::string(searchBuf_) + "\"", L_.W * 0.6f);
		PutTextCenter(dl, F_.mono, L_.W * 0.5f, L_.H * 0.36f + F_.title[1].size + 12.0f * s, P.muted, q.c_str());
		return;
	}

	if (lastWallIndex_ != cur)
	{
		lastWallIndex_ = cur;
		if (cur >= 0)
		{
			const float rowTop = (cur / cols) * rowH;
			if (rowTop < wallTarget_ || rowTop + rowH > wallTarget_ + viewH) wallTarget_ = rowTop - viewH * 0.35f;
		}
	}
	const ImVec2 mouse = io.MousePos;
	const bool overWall = InRect(mouse, x0 - 20.0f * s, y0, x1 + 20.0f * s, y1);
	if (overWall && windowHot()) wallTarget_ -= io.MouseWheel * 80.0f * s;
	wallTarget_ = Clampf(wallTarget_, 0.0f, maxScroll);
	wallScroll_ = snapScroll_ ? wallTarget_ : wallScroll_ + (wallTarget_ - wallScroll_) * std::min(1.0f, dt * 12.0f);

	int hover = -1;
	dl->PushClipRect(ImVec2(x0 - 24.0f * s, y0), ImVec2(x1 + 24.0f * s, y1), true);
	for (int i = 0; i < n; ++i)
	{
		const int id = items[i];   // the real album / track number
		const int row = i / cols, col = i % cols;
		const float tx = gx + col * (tile + gapX);
		const float ty = y0 + row * rowH - wallScroll_;
		if (ty + rowH < y0 || ty > y1) continue;

		const bool hov = windowHot() && InRect(mouse, tx, ty, tx + tile, ty + tile) && InRect(mouse, x0 - 24.0f * s, y0, x1 + 24.0f * s, y1);
		if (hov) hover = i;

		const float up = hov ? 4.0f * s : 0.0f;
		const ImVec2 p(tx, ty - up);
		SoftShadow(dl, p, ImVec2(p.x + tile, p.y + tile), 2.0f * s, 16.0f * s, hov ? 0.22f : 0.14f, 8.0f * s);

		std::string title, line2;
		if (albumMode)
		{
			const Album& a = (*albums_)[id];
			drawAlbumCover(dl, p, tile, a, false);
			title = a.title.empty() ? std::string("Unknown album") : a.title;
			line2 = a.artist.empty() ? std::string("Unknown artist") : a.artist;
		}
		else
		{
			const Track* t = playlist_.at(id);
			if (!t) continue;
			drawCover(dl, p, tile, *t, false);
			title = t->title;
			line2 = t->artist.empty() ? std::string("Unknown artist") : t->artist;
		}
		if (i == cur)
			dl->AddRect(ImVec2(p.x - 3.0f * s, p.y - 3.0f * s), ImVec2(p.x + tile + 3.0f * s, p.y + tile + 3.0f * s), P.ink, 2.0f * s, 0, 2.0f * s);

		float ty2 = ty + tile + 10.0f * s;
		PutText(dl, F_.bold, ImVec2(tx, ty2), P.ink, Fit(F_.bold, title, tile).c_str());
		ty2 += F_.bold.size + 3.0f * s;
		PutText(dl, F_.caption, ImVec2(tx, ty2), P.muted, Fit(F_.caption, line2, tile).c_str());
		if (albumMode)
		{
			const Album& a = (*albums_)[id];
			std::string meta = TrackCount(static_cast<int>(a.trackIds.size()));
			if (a.year > 0) meta += kDot + std::to_string(a.year);
			PutText(dl, F_.mono, ImVec2(tx, ty2 + F_.caption.size + 4.0f * s), P.muted, Fit(F_.mono, meta, tile).c_str());
		}
	}
	dl->PopClipRect();

	if (hover >= 0)
	{
		ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
		if (ImGui::IsMouseClicked(ImGuiMouseButton_Left))
		{
			if (albumMode)
				openAlbum(items[hover]);
			else if (hover == cur)
				togglePlay();
			else
			{
				clearQueue();   // a song picked from the song wall plays in normal library order
				playIndex(items[hover]);
			}
		}
	}
}

// ---- album page: big cover on the left, numbered track list on the right -------------------

void PlayerUi::drawAlbumDetail(ImDrawList* dl, float dt)
{
	const float s = s_;
	const ImGuiIO& io = ImGui::GetIO();
	if (!albums_ || openAlbum_ < 0 || openAlbum_ >= static_cast<int>(albums_->size()))
	{
		openAlbum_ = -1;
		return;
	}
	const Album& a = (*albums_)[openAlbum_];
	std::vector<int> ids;
	albumTracks(openAlbum_, ids);

	const float W = L_.W;
	const float top = L_.wallTop, bottom = L_.wallBottom;
	const float viewH = bottom - top;
	const float left = 0.10f * W;
	const float cs = std::min(0.24f * W, viewH * 0.52f);
	const float listL = left + cs + 0.06f * W, listR = W - 0.10f * W;
	const ImVec2 mouse = io.MousePos;
	const bool winHover = windowHot();
	const bool thisAlbumQueued = (queueAlbum_ == openAlbum_);

	// back button
	{
		const float bh = 24.0f * s, by = top - 38.0f * s;
		const float bw = 22.0f * s + TextW(F_.mono, "ALBUMS") + 8.0f * s;
		ImGui::SetCursorScreenPos(ImVec2(left, by));
		if (ImGui::InvisibleButton("##albumback", ImVec2(bw, bh))) openAlbum_ = -1;
		const bool hov = ImGui::IsItemHovered();
		if (hov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
		const ImU32 col = hov ? P.ink : P.muted;
		const float cy = by + bh * 0.5f;
		dl->AddLine(ImVec2(left + 1.0f * s, cy), ImVec2(left + 14.0f * s, cy), col, 1.5f * s);
		dl->AddLine(ImVec2(left + 1.0f * s, cy), ImVec2(left + 6.0f * s, cy - 4.5f * s), col, 1.5f * s);
		dl->AddLine(ImVec2(left + 1.0f * s, cy), ImVec2(left + 6.0f * s, cy + 4.5f * s), col, 1.5f * s);
		PutText(dl, F_.mono, ImVec2(left + 22.0f * s, cy - F_.mono.size * 0.5f), col, "ALBUMS");
	}

	// left column: cover, names, details, play button
	SoftShadow(dl, ImVec2(left, top), ImVec2(left + cs, top + cs), 2.0f * s, 26.0f * s, 0.20f, 12.0f * s);
	drawAlbumCover(dl, ImVec2(left, top), cs, a, true);

	const float colW = cs + 0.03f * W;
	float y = top + cs + 20.0f * s;
	const UiFont& tf = F_.title[3];
	bool fits = true;
	const std::string title = a.title.empty() ? std::string("Unknown album") : a.title;
	for (const std::string& line : WrapLines(tf, title, colW, 2, fits))
	{
		PutText(dl, tf, ImVec2(left, y), P.ink, line.c_str());
		y += tf.size * 1.18f;
	}
	y += 2.0f * s;
	PutText(dl, F_.bold, ImVec2(left, y), P.muted, Fit(F_.bold, a.artist.empty() ? std::string("Unknown artist") : a.artist, colW).c_str());
	y += F_.bold.size + 6.0f * s;

	float total = 0.0f;
	for (int id : ids)
		if (const Track* t = playlist_.at(id)) total += t->duration;
	std::string meta = TrackCount(static_cast<int>(ids.size())) + kDot + std::to_string(static_cast<int>(total / 60.0f + 0.5f)) + " MIN";
	if (a.year > 0) meta += kDot + std::to_string(a.year);
	PutText(dl, F_.mono, ImVec2(left, y), P.muted, Fit(F_.mono, meta, colW).c_str());
	y += F_.mono.size + 16.0f * s;

	{
		const float bh = 36.0f * s, bw = 44.0f * s + TextW(F_.mono, "PAUSE") + 26.0f * s;
		const bool showPause = thisAlbumQueued && playingNow_;
		ImGui::SetCursorScreenPos(ImVec2(left, y));
		if (ImGui::InvisibleButton("##playalbum", ImVec2(bw, bh)) && !ids.empty())
		{
			if (thisAlbumQueued && player_.hasTrack())
				togglePlay();
			else
				playAlbum(openAlbum_, 0);
		}
		const bool hov = ImGui::IsItemHovered();
		if (hov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
		dl->AddRectFilled(ImVec2(left, y), ImVec2(left + bw, y + bh), hov ? Fade(P.ink, 0.88f) : P.ink, bh * 0.5f);
		const float iy = y + bh * 0.5f, ix = left + 24.0f * s;
		if (showPause)
		{
			dl->AddRectFilled(ImVec2(ix - 5.0f * s, iy - 6.0f * s), ImVec2(ix - 1.5f * s, iy + 6.0f * s), P.onInk, 1.0f * s);
			dl->AddRectFilled(ImVec2(ix + 1.5f * s, iy - 6.0f * s), ImVec2(ix + 5.0f * s, iy + 6.0f * s), P.onInk, 1.0f * s);
		}
		else
			dl->AddTriangleFilled(ImVec2(ix - 4.0f * s, iy - 7.0f * s), ImVec2(ix - 4.0f * s, iy + 7.0f * s), ImVec2(ix + 7.0f * s, iy), P.onInk);
		PutText(dl, F_.mono, ImVec2(left + 44.0f * s, iy - F_.mono.size * 0.5f), P.onInk, showPause ? "PAUSE" : "PLAY");
	}

	// right column: the track list
	const float rowH = 42.0f * s;
	const int count = static_cast<int>(ids.size());
	const float maxScroll = std::max(0.0f, count * rowH - viewH);
	if (winHover && InRect(mouse, listL - 20.0f * s, top, listR + 20.0f * s, bottom)) detailTarget_ -= io.MouseWheel * 70.0f * s;
	detailTarget_ = Clampf(detailTarget_, 0.0f, maxScroll);
	detailScroll_ = snapScroll_ ? detailTarget_ : detailScroll_ + (detailTarget_ - detailScroll_) * std::min(1.0f, dt * 12.0f);
	detailScroll_ = Clampf(detailScroll_, 0.0f, maxScroll);

	const float numW = 46.0f * s, durW = 64.0f * s;
	const float artistX = listL + (listR - listL) * 0.55f;
	const float titleMax = (detailShowArtist_ ? artistX - 12.0f * s : listR - durW) - (listL + numW);
	const float artistMax = listR - durW - artistX;
	const int curTrack = playlist_.currentIndex();
	const float now = static_cast<float>(ImGui::GetTime());

	int hover = -1;
	dl->PushClipRect(ImVec2(listL - 16.0f * s, top), ImVec2(listR + 16.0f * s, bottom), true);
	for (int k = 0; k < count; ++k)
	{
		const float ry = top + k * rowH - detailScroll_;
		if (ry + rowH < top || ry > bottom) continue;
		const Track* t = playlist_.at(ids[k]);
		if (!t) continue;

		const bool hov = winHover && InRect(mouse, listL - 12.0f * s, ry, listR + 12.0f * s, ry + rowH) && InRect(mouse, listL, top, listR, bottom);
		if (hov) hover = k;
		const bool isCur = (ids[k] == curTrack);
		const float cy = ry + rowH * 0.5f;

		if (hov) dl->AddRectFilled(ImVec2(listL - 12.0f * s, ry + 2.0f * s), ImVec2(listR + 12.0f * s, ry + rowH - 2.0f * s), Fade(P.ink, 0.06f), 8.0f * s);

		if (isCur)
		{
			// little "equalizer" bars on the playing track
			for (int b = 0; b < 3; ++b)
			{
				const float bh = (playingNow_ ? 4.0f + 9.0f * (0.5f + 0.5f * std::sin(now * 6.0f + b * 1.7f)) : 8.0f) * s;
				const float bx = listL + b * 5.0f * s;
				dl->AddRectFilled(ImVec2(bx, cy + 7.0f * s - bh), ImVec2(bx + 3.0f * s, cy + 7.0f * s), P.ink, 1.0f * s);
			}
		}
		else
		{
			char num[16];
			std::snprintf(num, sizeof num, "%d", k + 1);
			PutText(dl, F_.mono, ImVec2(listL, cy - F_.mono.size * 0.5f), P.muted, num);
		}

		const UiFont& tf2 = isCur ? F_.bold : F_.body;
		PutText(dl, tf2, ImVec2(listL + numW, cy - tf2.size * 0.5f), P.ink, Fit(tf2, t->title, titleMax).c_str());
		if (detailShowArtist_)
			PutText(dl, F_.caption, ImVec2(artistX, cy - F_.caption.size * 0.5f), P.muted, Fit(F_.caption, t->artist, artistMax).c_str());
		PutTextRight(dl, F_.mono, listR, cy - F_.mono.size * 0.5f, P.muted, FormatTime(t->duration).c_str());
		dl->AddLine(ImVec2(listL, ry + rowH - 1.0f), ImVec2(listR, ry + rowH - 1.0f), Fade(P.ink, 0.08f), 1.0f);
	}
	dl->PopClipRect();

	if (hover >= 0)
	{
		ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
		if (ImGui::IsMouseClicked(ImGuiMouseButton_Left))
		{
			if (thisAlbumQueued && ids[hover] == curTrack)
				togglePlay();
			else
				playAlbum(openAlbum_, hover);
		}
	}
}

// ---- mini player ----------------------------------------------------------------------

namespace
{
	// A horizontal bar you can click or drag. Returns the fraction under the mouse while it is held.
	bool DragBar(const char* id, float x, float y, float w, float h, float* fracOut, bool* releasedOut, bool* hoveredOut)
	{
		ImGui::SetCursorScreenPos(ImVec2(x, y - 9.0f));
		ImGui::InvisibleButton(id, ImVec2(w, h + 18.0f));
		const bool active = ImGui::IsItemActive();
		*hoveredOut = ImGui::IsItemHovered();
		*releasedOut = ImGui::IsItemDeactivated();
		if (active) *fracOut = Clamp01((ImGui::GetIO().MousePos.x - x) / w);
		return active;
	}
}  // namespace

void PlayerUi::drawMiniPlayer(ImDrawList* dl, const Track* cur)
{
	const float s = s_;
	const float cx = L_.cardX, cy = L_.cardY, cw = L_.cardW, ch = L_.cardH;
	const float pad = 14.0f * s;

	SoftShadow(dl, ImVec2(cx, cy), ImVec2(cx + cw, cy + ch), 14.0f * s, 22.0f * s, 0.22f, 10.0f * s);
	dl->AddRectFilled(ImVec2(cx, cy), ImVec2(cx + cw, cy + ch), P.card, 14.0f * s);
	dl->AddRect(ImVec2(cx, cy), ImVec2(cx + cw, cy + ch), P.cardEdge, 14.0f * s, 0, 1.0f);

	const bool have = cur != nullptr;

	// row 1: thumbnail, title, controls
	const float thumb = 52.0f * s;
	const float r1 = cy + pad;
	if (have)
		drawCover(dl, ImVec2(cx + pad, r1), thumb, *cur, false);
	else
		dl->AddRectFilled(ImVec2(cx + pad, r1), ImVec2(cx + pad + thumb, r1 + thumb), P.thumb);

	const float btnY = r1 + thumb * 0.5f;
	const float ctrlRight = cx + cw - pad;
	const float nextX = ctrlRight - 14.0f * s;
	const float playX = nextX - 14.0f * s - 5.0f * s - 19.0f * s;
	const float prevX = playX - 19.0f * s - 5.0f * s - 14.0f * s;

	const float textX = cx + pad + thumb + 12.0f * s;
	const float textW = (prevX - 14.0f * s) - textX - 6.0f * s;
	if (have)
	{
		PutText(dl, F_.bold, ImVec2(textX, btnY - F_.bold.size - 1.0f * s), P.ink, Fit(F_.bold, cur->title, textW).c_str());
		PutText(dl, F_.caption, ImVec2(textX, btnY + 3.0f * s), P.muted,
			Fit(F_.caption, cur->artist.empty() ? std::string("Unknown artist") : cur->artist, textW).c_str());
	}

	// previous / next
	// follows the album being played (if any), not just the library order
	const bool canPrev = have && canStep(-1);
	const bool canNext = have && canStep(+1);
	for (int which = 0; which < 2; ++which)
	{
		const float bx = which == 0 ? prevX : nextX;
		const bool can = which == 0 ? canPrev : canNext;
		ImGui::SetCursorScreenPos(ImVec2(bx - 14.0f * s, btnY - 14.0f * s));
		ImGui::PushID(which);
		const bool pressed = ImGui::InvisibleButton("##skip", ImVec2(28.0f * s, 28.0f * s));
		ImGui::PopID();
		const bool hov = ImGui::IsItemHovered();
		if (pressed && can) step(which == 0 ? -1 : +1);
		if (hov && can) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);

		const ImU32 col = can ? (hov ? P.ink : Fade(P.ink, 0.78f)) : Fade(P.ink, 0.22f);
		const float d = which == 0 ? -1.0f : 1.0f;  // direction of the triangle
		const float tw = 8.0f * s, th = 7.0f * s;
		dl->AddTriangleFilled(ImVec2(bx + d * tw * 0.7f, btnY), ImVec2(bx - d * tw * 0.3f, btnY - th), ImVec2(bx - d * tw * 0.3f, btnY + th), col);
		dl->AddRectFilled(ImVec2(bx + d * tw * 0.7f - (d > 0 ? 0.0f : 2.0f * s), btnY - th),
			ImVec2(bx + d * tw * 0.7f + (d > 0 ? 2.0f * s : 0.0f), btnY + th), col);
	}

	// play / pause
	{
		const float pr = 19.0f * s;
		ImGui::SetCursorScreenPos(ImVec2(playX - pr, btnY - pr));
		const bool pressed = ImGui::InvisibleButton("##playpause", ImVec2(pr * 2.0f, pr * 2.0f));
		const bool hov = ImGui::IsItemHovered();
		const bool down = ImGui::IsItemActive();
		if (pressed && have) togglePlay();
		if (hov && have) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
		// swells a little under the mouse, shrinks a little while pressed (smoothly)
		const float step = std::min(1.0f, ImGui::GetIO().DeltaTime * 16.0f);
		playHoverT_ += ((hov && have) ? 1.0f - playHoverT_ : -playHoverT_) * step;
		playPressT_ += ((down && have) ? 1.0f - playPressT_ : -playPressT_) * step;
		const float k = 1.0f + 0.08f * playHoverT_ - 0.10f * playPressT_;
		dl->AddCircleFilled(ImVec2(playX, btnY), pr * k, have ? P.ink : Fade(P.ink, 0.25f), 40);
		if (playingNow_)
		{
			dl->AddRectFilled(ImVec2(playX - 6.0f * s * k, btnY - 7.0f * s * k), ImVec2(playX - 2.0f * s * k, btnY + 7.0f * s * k), P.onInk, 1.0f * s);
			dl->AddRectFilled(ImVec2(playX + 2.0f * s * k, btnY - 7.0f * s * k), ImVec2(playX + 6.0f * s * k, btnY + 7.0f * s * k), P.onInk, 1.0f * s);
		}
		else
			dl->AddTriangleFilled(ImVec2(playX - 5.0f * s * k, btnY - 8.0f * s * k), ImVec2(playX - 5.0f * s * k, btnY + 8.0f * s * k),
				ImVec2(playX + 8.0f * s * k, btnY), P.onInk);
	}

	// row 2: progress
	const float r2 = cy + pad + thumb + 20.0f * s;
	const float timeW = 38.0f * s;
	const float barX = cx + pad + timeW, barW = cw - 2.0f * pad - 2.0f * timeW, barH = 4.0f * s;
	{
		float frac = seekDrag_ ? seekFrac_ : (curLen_ > 0.0f ? Clamp01(pos_ / curLen_) : 0.0f);
		float dragFrac = seekFrac_;
		bool released = false, hov = false;
		const bool active = have && DragBar("##seek", barX, r2, barW, barH, &dragFrac, &released, &hov);
		if (active)
		{
			seekDrag_ = true;
			seekFrac_ = dragFrac;
			frac = dragFrac;
		}
		if (released && seekDrag_)
		{
			seekDrag_ = false;
			if (curLen_ > 0.0f && player_.seek(seekFrac_ * curLen_)) ended_ = false;
		}
		if (hov && have) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);

		dl->AddRectFilled(ImVec2(barX, r2 - barH * 0.5f), ImVec2(barX + barW, r2 + barH * 0.5f), P.track, barH);
		dl->AddRectFilled(ImVec2(barX, r2 - barH * 0.5f), ImVec2(barX + barW * frac, r2 + barH * 0.5f), P.ink, barH);
		if (have && (hov || active)) dl->AddCircleFilled(ImVec2(barX + barW * frac, r2), 5.5f * s, P.ink, 20);

		const float shown = (seekDrag_ ? seekFrac_ * curLen_ : pos_);
		PutText(dl, F_.mono, ImVec2(cx + pad, r2 - F_.mono.size * 0.5f), P.muted, FormatTime(have ? shown : 0.0f).c_str());
		PutTextRight(dl, F_.mono, cx + cw - pad, r2 - F_.mono.size * 0.5f, P.muted, FormatTime(have ? curLen_ : 0.0f).c_str());
	}

	// row 3: volume
	{
		const float r3 = r2 + 22.0f * s;
		const float vx = cx + pad + timeW, vw = 120.0f * s, vh = 3.0f * s;
		PutText(dl, F_.mono, ImVec2(cx + pad, r3 - F_.mono.size * 0.5f), P.muted, "VOL");
		float vol = player_.getVolume();
		float dragVol = vol;
		bool released = false, hov = false;
		if (DragBar("##volume", vx, r3, vw, vh, &dragVol, &released, &hov))
		{
			player_.setVolume(dragVol);
			vol = dragVol;
		}
		if (hov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
		dl->AddRectFilled(ImVec2(vx, r3 - vh * 0.5f), ImVec2(vx + vw, r3 + vh * 0.5f), P.track, vh);
		dl->AddRectFilled(ImVec2(vx, r3 - vh * 0.5f), ImVec2(vx + vw * vol, r3 + vh * 0.5f), Fade(P.ink, 0.85f), vh);
		dl->AddCircleFilled(ImVec2(vx + vw * vol, r3), 4.5f * s, P.ink, 16);
		char pct[16];
		std::snprintf(pct, sizeof pct, "%d%%", static_cast<int>(vol * 100.0f + 0.5f));
		PutText(dl, F_.mono, ImVec2(vx + vw + 10.0f * s, r3 - F_.mono.size * 0.5f), P.muted, pct);

		// lyrics, shuffle and repeat, at the right end of this row
		const float bs = 26.0f * s;
		const bool lyricsBtn = static_cast<bool>(lyricsFn_) && shelfView_;
		const int n = lyricsBtn ? 3 : 2;
		for (int k = 0; k < n; ++k)
		{
			const int kind = lyricsBtn ? k : k + 1;   // 0 lyrics, 1 shuffle, 2 repeat
			const float bx = cx + cw - pad - bs * static_cast<float>(n - k);
			const float by = r3 - bs * 0.5f;
			ImGui::SetCursorScreenPos(ImVec2(bx, by));
			ImGui::PushID(100 + kind);
			const bool pressed = ImGui::InvisibleButton("##mode", ImVec2(bs, bs));
			ImGui::PopID();
			const bool hov = ImGui::IsItemHovered();
			const bool active = kind == 0 ? lyricsOn_ : kind == 1 ? shuffle_ : repeat_ != 0;
			if (hov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
			if (pressed) { if (kind == 0) toggleLyrics(); else if (kind == 1) toggleShuffle(); else cycleRepeat(); }

			if (active)
				dl->AddRectFilled(ImVec2(bx, by), ImVec2(bx + bs, by + bs), Fade(P.ink, 0.12f), 7.0f * s);
			const ImU32 col = (active || hov) ? P.ink : P.muted;
			const float lw = 1.6f * s;
			const ImVec2 c(bx + bs * 0.5f, r3);
			auto pt = [&](float x, float y) { return ImVec2(c.x + x * s, c.y + y * s); };
			if (kind == 0)
			{
				// three lines of text, the last one shorter
				dl->AddLine(pt(-7, -4.5f), pt(7, -4.5f), col, lw);
				dl->AddLine(pt(-7, 0), pt(7, 0), col, lw);
				dl->AddLine(pt(-7, 4.5f), pt(1, 4.5f), col, lw);
			}
			else if (kind == 1)
			{
				const ImVec2 a[4] = { pt(-7, -4), pt(-3, -4), pt(3, 4), pt(7, 4) };
				const ImVec2 b[4] = { pt(-7, 4), pt(-3, 4), pt(3, -4), pt(7, -4) };
				dl->AddPolyline(a, 4, col, 0, lw);
				dl->AddPolyline(b, 4, col, 0, lw);
				dl->AddTriangleFilled(pt(9, 4), pt(5.5f, 1.5f), pt(5.5f, 6.5f), col);
				dl->AddTriangleFilled(pt(9, -4), pt(5.5f, -6.5f), pt(5.5f, -1.5f), col);
			}
			else
			{
				const ImVec2 a[3] = { pt(-7, 1.5f), pt(-7, -4.5f), pt(3, -4.5f) };
				const ImVec2 b[3] = { pt(7, -1.5f), pt(7, 4.5f), pt(-3, 4.5f) };
				dl->AddPolyline(a, 3, col, 0, lw);
				dl->AddPolyline(b, 3, col, 0, lw);
				dl->AddTriangleFilled(pt(7, -4.5f), pt(3.5f, -7.0f), pt(3.5f, -2.0f), col);
				dl->AddTriangleFilled(pt(-7, 4.5f), pt(-3.5f, 2.0f), pt(-3.5f, 7.0f), col);
				if (repeat_ == kRepeatOne)   // a small "1" in the middle
				{
					dl->AddLine(pt(0, -2.5f), pt(0, 2.5f), col, lw);
					dl->AddLine(pt(-1.6f, -1.2f), pt(0, -2.5f), col, lw);
				}
			}
		}
	}
}

// Starts reading the lyrics of the current song on a helper thread, and collects them when ready.
void PlayerUi::updateLyrics()
{
	const Track* t = playlist_.current();
	if (!lyricsFn_ || !t) return;
	if (t->filePath != lyricsPath_)
	{
		lyricsPath_ = t->filePath;
		lyrics_.clear();
		lyricsState_ = 1;
		lyricsLayoutW_ = -1.0f;
		lyricsSnap_ = true;
		lyricScroll_ = lyricTarget_ = 0.0f;
		lyricBrowse_ = 0.0f;
		const LyricsFn fn = lyricsFn_;
		const std::filesystem::path p = t->filePath;
		lyricsFuture_ = std::async(std::launch::async, [fn, p]() -> std::string
			{
				try { return fn(p); }
				catch (...) { return std::string(); }
			});
	}
	if (lyricsState_ == 1 && lyricsFuture_.valid() && lyricsFuture_.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
	{
		ParseLyrics(lyricsFuture_.get(), lyrics_, lyricsSynced_);
		lyricsState_ = lyrics_.empty() ? 3 : 2;
		lyricsLayoutW_ = -1.0f;
		lyricsSnap_ = true;
	}
}

// The lyrics panel on the left: the song's name, then the lyrics. Synced lyrics follow the song (click a
// line to jump there); plain lyrics can be scrolled with the mouse wheel.
void PlayerUi::drawLyrics(ImDrawList* dl, const Track* cur, float dt, float alpha)
{
	const float s = s_;
	const float x0 = L_.lyricsL, x1 = L_.lyricsR, y0 = L_.lyricsT, y1 = L_.lyricsB;
	const float w = x1 - x0;
	if (!cur || w < 120.0f * s || y1 - y0 < 120.0f * s) return;
	const ImGuiIO& io = ImGui::GetIO();

	// header: artist and title
	float y = y0;
	PutText(dl, F_.mono, ImVec2(x0, y), Fade(P.muted, alpha),
		Fit(F_.mono, UpperAscii(cur->artist.empty() ? std::string("UNKNOWN ARTIST") : cur->artist), w).c_str());
	y += F_.mono.size + 8.0f * s;
	bool fits = true;
	for (const std::string& line : WrapLines(F_.title[3], UpperAscii(cur->title), w, 2, fits))
	{
		PutText(dl, F_.title[3], ImVec2(x0, y), Fade(P.ink, alpha), line.c_str());
		y += F_.title[3].size;
	}
	y += 12.0f * s;
	dl->AddLine(ImVec2(x0, y), ImVec2(x0 + 36.0f * s, y), Fade(P.ink, 0.22f * alpha), 2.0f * s);
	if (lyricsState_ == 2 && !lyricsSynced_)
		PutText(dl, F_.mono, ImVec2(x0 + 48.0f * s, y - F_.mono.size * 0.5f), Fade(P.muted, 0.8f * alpha), "NOT SYNCED");
	y += 16.0f * s;

	const float bt = y, bb = y1, bodyH = bb - bt;
	if (bodyH < 60.0f * s) return;

	if (lyricsState_ == 1)
	{
		PutText(dl, F_.mono, ImVec2(x0, bt), Fade(P.muted, alpha), "LOADING LYRICS...");
		return;
	}
	if (lyricsState_ != 2)
	{
		if (lyricsState_ == 3) PutText(dl, F_.mono, ImVec2(x0, bt), Fade(P.muted, alpha), "NO LYRICS IN THIS FILE");
		return;
	}

	// cut every line to the panel width (again only when the width changes)
	if (std::fabs(lyricsLayoutW_ - w) > 0.5f)
	{
		const float lineH = F_.lyric.size * 1.28f;
		const float gap = (lyricsSynced_ ? 16.0f : 4.0f) * s;
		float yy = 0.0f;
		for (LyricLine& l : lyrics_)
		{
			l.wrap.clear();
			if (!l.text.empty())
			{
				bool f = true;
				l.wrap = WrapLines(F_.lyric, l.text, w - 4.0f * s, 6, f);
				l.h = static_cast<float>(l.wrap.size()) * lineH;
			}
			else if (lyricsSynced_)
			{
				l.wrap.push_back("\xC2\xB7 \xC2\xB7 \xC2\xB7");   // a gap in the singing: · · ·
				l.h = lineH;
			}
			else
				l.h = lineH * 0.5f;
			l.y = yy;
			yy += l.h + gap;
		}
		lyricsLayoutW_ = w;
		lyricsTotalH_ = yy;
	}

	// which line is being sung (synced only)
	int active = -1;
	if (lyricsSynced_)
		for (int i = 0; i < static_cast<int>(lyrics_.size()); ++i)
		{
			if (lyrics_[i].time <= pos_ + 0.15f) active = i;
			else break;
		}

	const float maxScroll = std::max(0.0f, lyricsTotalH_ - bodyH * 0.5f);
	const ImVec2 mouse = io.MousePos;
	const bool overPanel = !menuOpen_ && InRect(mouse, x0, bt, x1, bb);
	// The mouse wheel scrolls both kinds. Synced lyrics normally follow the song; after you scroll they
	// stay where you put them for 3 seconds, then glide back to the line being sung.
	float target = 0.0f;
	if (overPanel && io.MouseWheel != 0.0f)
	{
		if (lyricsSynced_ && lyricBrowse_ <= 0.0f) lyricTarget_ = lyricScroll_;   // start from what is on screen
		lyricTarget_ -= io.MouseWheel * 72.0f * s;
		lyricBrowse_ = 3.0f;
	}
	if (lyricsSynced_ && lyricBrowse_ > 0.0f) lyricBrowse_ -= dt;
	if (lyricsSynced_ && lyricBrowse_ <= 0.0f)
		target = active >= 0 ? lyrics_[active].y + lyrics_[active].h * 0.5f - bodyH * 0.40f : 0.0f;
	else
		target = lyricTarget_;
	target = Clampf(target, 0.0f, maxScroll);
	if (!lyricsSynced_ || lyricBrowse_ > 0.0f) lyricTarget_ = target;
	if (lyricsSnap_) { lyricScroll_ = target; lyricsSnap_ = false; }
	else lyricScroll_ += (target - lyricScroll_) * std::min(1.0f, dt * 7.0f);

	const float lineH = F_.lyric.size * 1.28f;
	const float fadeH = 40.0f * s;
	dl->PushClipRect(ImVec2(x0 - 6.0f * s, bt), ImVec2(x1 + 6.0f * s, bb), true);
	for (int i = 0; i < static_cast<int>(lyrics_.size()); ++i)
	{
		const LyricLine& l = lyrics_[i];
		const float top = bt + l.y - lyricScroll_;
		if (top > bb || top + l.h < bt) continue;

		float a = 0.85f;   // plain lyrics: all lines alike
		if (lyricsSynced_)
		{
			const int d = std::abs(i - active);
			a = (active < 0) ? 0.5f : (i == active ? 1.0f : Clampf(0.55f - 0.09f * static_cast<float>(d - 1), 0.16f, 0.55f));
		}

		// click a line to jump to it
		if (lyricsSynced_ && alpha > 0.9f)
		{
			const float c0 = std::max(top, bt), c1 = std::min(top + l.h, bb);
			if (c1 - c0 > 4.0f * s)
			{
				ImGui::SetCursorScreenPos(ImVec2(x0, c0));
				ImGui::PushID(i);
				const bool clicked = ImGui::InvisibleButton("##lyric", ImVec2(w, c1 - c0));
				ImGui::PopID();
				if (ImGui::IsItemHovered())
				{
					ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
					a = std::max(a, 0.85f);
				}
				if (clicked && player_.seek(l.time))
				{
					ended_ = false;
					lyricBrowse_ = 0.0f;   // follow the song again
				}
			}
		}

		for (size_t k = 0; k < l.wrap.size(); ++k)
		{
			const float ly = top + static_cast<float>(k) * lineH;
			const float cy = ly + lineH * 0.5f;
			const float edge = Clampf((cy - bt) / fadeH, 0.0f, 1.0f) * Clampf((bb - cy) / fadeH, 0.0f, 1.0f);
			PutText(dl, F_.lyric, ImVec2(x0, ly + (lineH - F_.lyric.size) * 0.5f), Fade(P.ink, a * edge * alpha), l.wrap[k].c_str());
		}
	}
	dl->PopClipRect();
}

// A pill with a small spinner while a folder is being scanned.
// A small note that sits on top of the player card, made of the same material as the card
// (same fill, edge and shadow), with a thin coloured bar on its left. It slides up a little as it appears.
void PlayerUi::drawNote(ImDrawList* dl, const std::string& message, bool error, bool spinner, float alpha)
{
	if (alpha <= 0.01f) return;
	const float s = s_;
	const float padX = 14.0f * s, barW = 3.0f * s;
	const float spin = spinner ? 12.0f * s + 8.0f * s : 0.0f;
	const std::string text = Fit(F_.bold, message, L_.cardW - 2.0f * padX - barW - spin - 8.0f * s);
	const float w = barW + padX + spin + TextW(F_.bold, text.c_str()) + padX;
	const float h = F_.bold.size + 20.0f * s;
	const float x = L_.cardX;
	const float y = L_.cardY - h - 8.0f * s + (1.0f - alpha) * 6.0f * s;   // slides up while it fades in

	SoftShadow(dl, ImVec2(x, y), ImVec2(x + w, y + h), 10.0f * s, 14.0f * s, 0.16f * alpha, 5.0f * s);
	dl->AddRectFilled(ImVec2(x, y), ImVec2(x + w, y + h), Fade(P.card, alpha), 10.0f * s);
	dl->AddRect(ImVec2(x, y), ImVec2(x + w, y + h), Fade(P.cardEdge, alpha), 10.0f * s, 0, 1.0f);

	// the coloured bar on the left: ink normally, red for an error
	const ImU32 accent = error ? IM_COL32(205, 72, 84, 255) : P.ink;
	dl->AddRectFilled(ImVec2(x + padX * 0.5f - barW * 0.5f, y + 8.0f * s), ImVec2(x + padX * 0.5f + barW * 0.5f, y + h - 8.0f * s),
		Fade(accent, alpha), barW * 0.5f);

	float tx = x + barW + padX;
	if (spinner)
	{
		// three quarters of a circle that turns
		const ImVec2 c(tx + 6.0f * s, y + h * 0.5f);
		const float a0 = static_cast<float>(ImGui::GetTime()) * 6.0f;
		const float r = 5.0f * s;
		ImVec2 pts[14];
		for (int i = 0; i < 14; ++i)
		{
			const float a = a0 + i * (4.7f / 13.0f);
			pts[i] = ImVec2(c.x + std::cos(a) * r, c.y + std::sin(a) * r);
		}
		dl->AddPolyline(pts, 14, Fade(P.ink, alpha), 0, 1.6f * s);
		tx += spin;
	}
	PutText(dl, F_.bold, ImVec2(tx, y + (h - F_.bold.size) * 0.5f), Fade(P.ink, alpha), text.c_str());
}

void PlayerUi::drawLoading(ImDrawList* dl)
{
	std::string text = "Loading your music";
	if (loadScanned_ > 0) text += "  \xC2\xB7  " + std::to_string(loadScanned_) + (loadScanned_ == 1 ? " song" : " songs");
	drawNote(dl, text, false, true, 1.0f);
}

void PlayerUi::drawToast(ImDrawList* dl)
{
	if (loading_)
	{
		drawLoading(dl);
		return;
	}
	const double now = ImGui::GetTime();
	if (toast_.empty() || now > toastUntil_) return;
	const float inA = Clampf(static_cast<float>(now - (toastUntil_ - 4.0)) / 0.20f, 0.0f, 1.0f);
	const float outA = Clampf(static_cast<float>(toastUntil_ - now) / 0.30f, 0.0f, 1.0f);
	drawNote(dl, toast_, toastError_, false, std::min(inA, outA));
}