# Screech

A small, fast, **fully offline** music player for Windows. No accounts, no internet, no streaming. Screech plays the music in your folder and shows it as a room: a record on a turntable, a sleeve, and a bookshelf of spines.

![Shelf view](docs/shelf.png)

## Features

- **Shelf and Wall views.** Shelf shows the current song with a vinyl and sleeve. Wall shows your albums as a grid of covers.
- **Albums.** Tracks are grouped automatically from their tags. Next and previous stay inside the album.
- **Lyrics.** Shows lyrics embedded in the file's tags, synced (LRC) or plain. Synced lyrics follow the song, you can click a line to jump there, and scrolling with the mouse wheel is free. Songs without lyrics play normally with no lyrics panel.
- **Search** across titles, artists and albums (`Ctrl+F`).
- **Shuffle and repeat**, volume, seek bar.
- **Light and dark themes**, including the window title bar.
- **System tray.** Close the window and Screech keeps playing from the tray with very little memory. Media keys work globally. This can be turned off in the menu.
- **Full screen** with `F11`.
- **Remembers** your folder, theme, volume and window position.
- **Fast start.** The library is scanned on a background thread and cached.

| Lyrics (dark) | Albums |
|---|---|
| ![Lyrics](docs/lyrics-dark.png) | ![Albums](docs/albums.png) |

![Album page](docs/album-page-dark.png)

> The screenshots use made-up songs and artists.

## Download and run

1. Download the latest zip from the **Releases** page and extract it anywhere.
2. Keep these files together in the same folder:
   - `Screech.exe`
   - `tag.dll`
   - `libz.dll`
3. Run `Screech.exe`. On first start it uses your Music folder. Change it any time from the three-dot menu, **Choose folder...**

Windows may show a SmartScreen warning because the app is not code-signed. Choose **More info**, then **Run anyway**.

If Windows says a VC++ runtime DLL is missing, install the *Microsoft Visual C++ Redistributable (x64)*.

## Supported formats

MP3, FLAC, WAV, OGG (anything miniaudio can decode). Tags, covers and lyrics are read with TagLib.

## Keyboard shortcuts

| Key | Action |
|---|---|
| `Space` | Play / pause |
| `Left` / `Right` | Seek backward / forward |
| `Up` / `Down` | Volume up / down |
| `S` | Shuffle |
| `R` | Repeat |
| `T` | Switch theme |
| `L` | Show / hide lyrics |
| `Ctrl+F` | Search |
| `F11` | Full screen |
| `Esc` | Close search / menu, or leave full screen |
| Media Play/Pause, Next, Previous, Stop | Work even when the window is hidden |

## Build from source

Requirements: Windows, Visual Studio 2022 (Desktop development with C++), CMake, and [vcpkg](https://github.com/microsoft/vcpkg).

```
vcpkg install taglib:x64-windows
```

Then open the folder in Visual Studio (File > Open > Folder), choose the **x64-Release** configuration and build. The executable is called `Screech.exe`. Copy `tag.dll` and `libz.dll` from the vcpkg output next to it.

Run `Screech.exe --console` to get a console window with log output.

## Where data is stored

`%APPDATA%\Screech\` holds the settings, the library cache (`library.cache`) and the window position (`window.ini`). Delete the folder to reset everything. Your music files are never modified.

## Built with

- [miniaudio](https://miniaud.io) for playback (public domain / MIT-0)
- [Dear ImGui](https://github.com/ocornut/imgui) for the interface (MIT)
- [TagLib](https://taglib.org) for tags, covers and lyrics (LGPL)
- [stb_image](https://github.com/nothings/stb) for image decoding (public domain / MIT)

## License

Screech is released under the [MIT License](LICENSE).
