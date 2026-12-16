#pragma once
// GuiUi.h - the player's look and feel, drawn with Dear ImGui.
// Nothing in here touches Win32 or DirectX, so it only needs imgui.h.

#include <cstdint>
#include <filesystem>
#include <functional>
#include <random>
#include <string>
#include <utility>
#include <vector>

struct ImFont;
struct ImDrawList;
struct ImVec2;
struct Track;
struct Album;
class AudioPlayer;
class Playlist;

// Loads a music folder. The window calls it (on the UI thread, between frames) after the user picks a
// folder. The back end replaces the playlist and the albums with the songs found in `folder` and returns
// how many songs it found, or -1 if it could not read the folder (then it must leave everything as it was).
// Search: gets the text typed in the search box and returns the numbers of the matching tracks
// (indexes into the Playlist). An empty result means "nothing matched".
using SearchFn = std::function<std::vector<int>(const std::string& query)>;

// Loads a music folder in the background. The window calls start() once and then poll() on every pass
// of its main loop until poll() stops returning -2.
struct FolderLoader
{
	// begin loading this folder; must return immediately (the scan runs on another thread)
	std::function<void(const std::filesystem::path& folder)> start;
	// -2 = still working (set `scanned` to the number of songs found so far)
	// otherwise the load is over and the NEW library is already in place:
	//   -1 = the folder could not be read (the old library must be left untouched)
	//    0 = no songs found (the library is now empty)
	//   N>0 = N songs loaded
	std::function<int(int& scanned)> poll;

	explicit operator bool() const { return static_cast<bool>(start) && static_cast<bool>(poll); }
};

// A font together with the pixel size it was loaded at.
struct UiFont
{
	ImFont* font = nullptr;
	float size = 0.0f;
};

struct UiFonts
{
	UiFont body;      // regular text
	UiFont bold;      // names, buttons
	UiFont caption;   // small captions
	UiFont mono;      // little uppercase labels
	UiFont spine;     // vertical text on the book spines
	UiFont clock;     // the time, top right
	UiFont title[4];  // big heading, largest to smallest
};

// Font files to use. Any that are empty or missing fall back to ImGui's built-in font.
struct UiFontFiles
{
	std::string regular, bold, black, mono, indic;
};

// A picture the UI can draw. `texture` is the GPU texture handle (what ImGui calls ImTextureID);
// u0..v1 select the square part of it that is shown (the middle, if the picture isn't square).
struct CoverImage
{
	uint64_t texture = 0;
	float u0 = 0, v0 = 0, u1 = 1, v1 = 1;
	uint32_t color = 0;   // average colour, packed like IM_COL32 (0xAABBGGRR)
};

// Supplies cover art. Implemented by the window code (Gui.cpp), because making a texture needs DirectX.
class CoverProvider
{
public:
	virtual ~CoverProvider() = default;
	// true and fills `out` if this file's cover is ready to draw; false if it has none or is still loading
	virtual bool get(const std::filesystem::path& file, CoverImage& out) = 0;
	// true once it is known that this file has no cover (so the UI can try the next track of an album)
	virtual bool failed(const std::filesystem::path& file) { (void)file; return false; }
};

// Call once after ImGui::CreateContext() and before the first frame.
void LoadUiFonts(UiFonts& out, float dpiScale, const UiFontFiles& files);

class PlayerUi
{
public:
	PlayerUi(AudioPlayer& player, Playlist& playlist);

	void setFonts(const UiFonts& fonts, float dpiScale);
	void setCoverProvider(CoverProvider* provider) { covers_ = provider; }   // optional

	// Albums, built by the back end. The vector must outlive this object; the window reads it every
	// frame. Each Album::trackIds entry is an index into the Playlist. Without albums (nullptr or empty)
	// the wall simply shows songs, as before.
	void setAlbums(const std::vector<Album>* albums) { albums_ = albums; refreshSearch(); }
	// Call after the library was rescanned or re-sorted (the old track indexes are no longer valid).
	void libraryChanged();
	// Opens an album's page on the wall (-1 closes it).
	void openAlbum(int index);
	// Wall shows albums (true) or songs (false).
	void showAlbumsOnWall(bool albums) { wallAlbums_ = albums; wallTarget_ = 0.0f; snapScroll_ = true; lastWallIndex_ = -2; }

	// The "choose folder" menu item needs this; without it the item is greyed out.
	void setFolderLoader(FolderLoader loader) { loader_ = std::move(loader); }

	// Optional: lets the user filter the songs and albums with the search box in the top bar.
	void setSearch(SearchFn search) { search_ = std::move(search); refreshSearch(); }
	void setSearchText(const std::string& text);   // opens the search box with this text (also handy for tests)
	// The window code (Gui.cpp) asks every frame: did the user click "Choose folder"? If so it opens the
	// system folder dialog (that cannot happen in the middle of a frame) and hands the result to folderChosen.
	bool takeFolderRequest() { const bool r = folderRequested_; folderRequested_ = false; return r; }
	void folderChosen(const std::filesystem::path& folder);

	// Light / dark theme. instant = skip the fade (use it for the starting theme).
	void setDark(bool dark, bool instant = false);
	bool isDark() const { return dark_; }

	// Playback housekeeping: starts the first song and moves on to the next one when a song ends.
	// Call it on EVERY pass of the main loop, even while the window is minimised and nothing is
	// being drawn, otherwise the music stops at the end of the current song.
	void update();

	// Call once per frame, between ImGui::NewFrame() and ImGui::Render().
	void draw();

	// Text for the window's title bar: the current song, or "Music Player" when nothing is loaded.
	std::string windowTitle() const;

private:
	struct Layout
	{
		float W = 0, H = 0, s = 1;
		float margin = 0;
		float coverS = 0, coverX = 0, coverY = 0;
		float discCx = 0, discCy = 0, discR = 0;
		float textLeft = 0, textBoxW = 0;
		float shelfL = 0, shelfR = 0, shelfBase = 0, spineMax = 0, liftPx = 0;
		float cardX = 0, cardY = 0, cardW = 0, cardH = 0;
		float wallTop = 0, wallBottom = 0;
	};

	// actions
	void playCurrent();
	void playIndex(int index);
	void togglePlay();
	void step(int direction);
	bool goNext();                                      // next song honouring shuffle / repeat; false if there is none
	int pickNext(int direction);                        // which track step() / auto-advance would play (-1 = none)
	int randomTrack();                                  // shuffle: a random track of the current scope, not played recently
	bool canStep(int direction) const;                  // are the previous / next buttons usable?
	void pushHistory(int index);
	void toggleShuffle();
	void cycleRepeat();
	void prefetchCovers();                              // asks for the covers of the current, next and previous song early
	int lastPrefetch_ = -2;
	int nextIndex(int direction) const;                 // next track to play, or -1 at the end of the queue
	void playAlbum(int albumIndex, int startPos);
	void clearQueue();
	bool hasAlbums() const { return albums_ && !albums_->empty(); }
	void albumTracks(int albumIndex, std::vector<int>& out) const;   // the album's valid track indexes
	void updateAutoAdvance();
	void pollFolderLoad();            // finishes a background folder load when it is ready
	void handleShortcuts();
	void showToast(const std::string& text, bool error = true);
	bool windowHot() const;   // is the mouse over our window and no menu open on top of it?
	void drawMenu(ImDrawList* dl);

	// drawing
	void computeLayout(float W, float H);
	void drawBackground(ImDrawList* dl, const Track* cur);
	void drawTopBar(ImDrawList* dl);
	void drawThemeButton(ImDrawList* dl);
	void drawHero(ImDrawList* dl, const Track& t, float dt);
	void drawHeroText(ImDrawList* dl, const Track& t);
	void drawShelf(ImDrawList* dl, float dt);
	void drawWall(ImDrawList* dl, float dt);
	void drawWallHeader(ImDrawList* dl, float gridLeft, bool albumMode);
	void drawAlbumDetail(ImDrawList* dl, float dt);
	void drawAlbumCover(ImDrawList* dl, ImVec2 p, float size, const Album& a, bool withLabels) const;
	void drawMiniPlayer(ImDrawList* dl, const Track* cur);
	void drawToast(ImDrawList* dl);
	void drawSearch(ImDrawList* dl, float rightX, float leftLimit, float y0);
	void openSearch();
	void closeSearch();
	void refreshSearch();
	void drawLoading(ImDrawList* dl);
	void drawCover(ImDrawList* dl, ImVec2 p, float size, const Track& t, bool withLabels) const;

	AudioPlayer& player_;
	Playlist& playlist_;
	UiFonts F_;
	CoverProvider* covers_ = nullptr;
	float s_ = 1.0f;
	Layout L_;

	bool shelfView_ = true;
	const std::vector<Album>* albums_ = nullptr;
	bool wallAlbums_ = true;          // wall shows albums (if there are any) or songs
	int openAlbum_ = -1;              // album page open on the wall
	bool detailShowArtist_ = false;   // album page: show an artist column (compilations)
	float detailScroll_ = 0.0f, detailTarget_ = 0.0f;
	std::vector<int> queue_;          // tracks of the album being played (empty = all songs)
	bool shuffle_ = false;
	int repeat_ = 0;                  // 0 = off, 1 = repeat all, 2 = repeat the current song
	std::vector<int> history_;        // songs played while shuffling (so "previous" can go back)
	std::mt19937 rng_{ std::random_device{}() };
	int queueAlbum_ = -1;
	std::vector<int> shelfItems_;     // track indexes shown on the shelf this frame
	bool dark_ = false;
	float themeT_ = 0.0f;   // 0 = light, 1 = dark; moves smoothly when the theme changes
	bool started_ = false;
	bool ended_ = false;
	bool playingNow_ = false;
	float curLen_ = 0.0f;
	float pos_ = 0.0f;

	// animation state
	float vinylAngle_ = 0.0f, vinylSpeed_ = 0.0f, arm_ = 0.0f;
	float shelfScroll_ = 0.0f, shelfTarget_ = 0.0f;
	float wallScroll_ = 0.0f, wallTarget_ = 0.0f;
	int lastShelfIndex_ = -2, lastWallIndex_ = -2;
	bool snapScroll_ = true;
	std::vector<float> lift_;
	std::vector<float> xs_, ws_, hs_;
	std::vector<uint32_t> keys_;

	// seek / volume dragging
	bool seekDrag_ = false;
	float seekFrac_ = 0.0f;

	SearchFn search_;
	char searchBuf_[128] = {};        // what is typed in the search box
	bool searchOpen_ = false;
	bool focusSearch_ = false;        // put the cursor in the box on the next frame
	bool searchActive_ = false;       // the box contains something: the wall and the shelf are filtered
	std::vector<int> hitTracks_;      // tracks that match
	std::vector<char> hitFlag_;       // hitFlag_[track] == 1 if it matches
	std::vector<int> hitAlbums_;      // albums that have at least one matching track
	std::vector<int> wallItems_;      // what the wall shows this frame (track or album numbers)
	FolderLoader loader_;
	bool loading_ = false;            // a folder is being scanned in the background
	int loadScanned_ = 0;             // songs found so far, for the "Loading..." pill
	bool menuOpen_ = false;          // the three-dot menu
	bool folderRequested_ = false;
	bool toastError_ = true;

	std::string toast_;
	double toastUntil_ = 0.0;
};