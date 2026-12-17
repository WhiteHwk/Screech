// Gui.cpp - Win32 window + DirectX 11 setup for Dear ImGui.
// This is the standard boilerplate from ImGui's "example_win32_directx11".
// The player's look and feel is in GuiUi.cpp.

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include "Gui.h"
#include "GuiUi.h"
#include "Cover.h"
#include "AudioPlayer.h"
#include "Playlist.h"
#include "Album.h"

#include <imgui.h>
#include <imgui_impl_win32.h>
#include <imgui_impl_dx11.h>

#include <windows.h>
#include <d3d11.h>
#include <dxgi.h>
#include <objbase.h>
#include <shobjidl.h>   // IFileOpenDialog
#include <shlobj.h>     // SHBrowseForFolderW (fallback)
#include <shellapi.h>   // Shell_NotifyIconW (tray icon)
#include <dwmapi.h>     // DwmSetWindowAttribute (title bar colours)
#pragma comment(lib, "dwmapi.lib")
#include <tchar.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

// the number of the icon inside the .exe; it must be the same number as in Screech.rc
constexpr int IDI_APPICON = 101;
constexpr int IDR_LOGO = 102;   // the logo PNG in Screech.rc

// Defined in imgui_impl_win32.cpp (hidden behind an #if in the header)
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

namespace
{
	// DirectX objects
	ID3D11Device* g_device = nullptr;
	ID3D11DeviceContext* g_context = nullptr;
	IDXGISwapChain* g_swapChain = nullptr;
	ID3D11RenderTargetView* g_renderTarget = nullptr;
	bool                    g_occluded = false;

	// ---- tray / media keys: shared between the window procedures and the main loop ----------------
	constexpr UINT WM_TRAYICON = WM_APP + 1;
	enum Cmd { CMD_SHOW = 1, CMD_PLAYPAUSE, CMD_NEXT, CMD_PREV, CMD_PAUSE, CMD_QUIT };
	int                     g_trayMode = 1;         // copy of PlayerUi::trayMode()
	bool                    g_hide = false;         // the window asked to go to the tray
	bool                    g_closed = false;       // the window was closed for real (quit)
	bool                    g_playing = false;      // for the tray menu text
	std::vector<int>        g_cmds;                 // commands waiting for the main loop
	UINT                    g_taskbarCreated = 0;   // Explorer restarted: the tray icon must be added again
	bool                    g_trayAdded = false;
	UINT                    g_resizeW = 0, g_resizeH = 0;

	void CreateRenderTarget()
	{
		ID3D11Texture2D* backBuffer = nullptr;
		g_swapChain->GetBuffer(0, IID_PPV_ARGS(&backBuffer));
		if (backBuffer)
		{
			g_device->CreateRenderTargetView(backBuffer, nullptr, &g_renderTarget);
			backBuffer->Release();
		}
	}

	void CleanupRenderTarget()
	{
		if (g_renderTarget) { g_renderTarget->Release(); g_renderTarget = nullptr; }
	}

	bool CreateDevice(HWND hWnd)
	{
		DXGI_SWAP_CHAIN_DESC sd = {};
		sd.BufferCount = 2;
		sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
		sd.BufferDesc.RefreshRate.Numerator = 60;
		sd.BufferDesc.RefreshRate.Denominator = 1;
		sd.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
		sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
		sd.OutputWindow = hWnd;
		sd.SampleDesc.Count = 1;
		sd.Windowed = TRUE;
		sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

		const D3D_FEATURE_LEVEL levels[2] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0 };
		D3D_FEATURE_LEVEL got;
		UINT flags = 0;
		HRESULT hr = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags,
			levels, 2, D3D11_SDK_VERSION, &sd, &g_swapChain, &g_device, &got, &g_context);
		if (hr == DXGI_ERROR_UNSUPPORTED) // no GPU: fall back to the software renderer
			hr = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, flags,
				levels, 2, D3D11_SDK_VERSION, &sd, &g_swapChain, &g_device, &got, &g_context);
		if (FAILED(hr)) return false;

		CreateRenderTarget();
		return true;
	}

	void CleanupDevice()
	{
		CleanupRenderTarget();
		if (g_swapChain) { g_swapChain->Release(); g_swapChain = nullptr; }
		if (g_context) { g_context->Release();   g_context = nullptr; }
		if (g_device) { g_device->Release();    g_device = nullptr; }
	}

	// ---- remembering the window's size and position ----------------------------------------------
	// Stored in %APPDATA%\Screech\window.ini as: left top right bottom maximized
	std::filesystem::path WindowFile()
	{
		wchar_t buf[MAX_PATH] = {};
		const DWORD n = ::GetEnvironmentVariableW(L"APPDATA", buf, MAX_PATH);
		if (n == 0 || n >= MAX_PATH) return {};
		return std::filesystem::path(buf) / L"Screech" / L"window.ini";
	}

	bool g_fullscreen = false;          // the window is full screen right now
	WINDOWPLACEMENT g_beforeFullscreen = {};   // where it was before

	// F11: the window loses its frame and covers the whole monitor; the same call brings it back.
	void ToggleFullscreen(HWND hwnd)
	{
		const LONG_PTR style = ::GetWindowLongPtrW(hwnd, GWL_STYLE);
		if (!g_fullscreen)
		{
			g_beforeFullscreen.length = sizeof(g_beforeFullscreen);
			MONITORINFO mi = {};
			mi.cbSize = sizeof(mi);
			if (!::GetWindowPlacement(hwnd, &g_beforeFullscreen) ||
				!::GetMonitorInfoW(::MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &mi))
				return;
			::SetWindowLongPtrW(hwnd, GWL_STYLE, style & ~static_cast<LONG_PTR>(WS_OVERLAPPEDWINDOW));
			::SetWindowPos(hwnd, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top,
				mi.rcMonitor.right - mi.rcMonitor.left, mi.rcMonitor.bottom - mi.rcMonitor.top,
				SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
			g_fullscreen = true;
		}
		else
		{
			::SetWindowLongPtrW(hwnd, GWL_STYLE, style | WS_OVERLAPPEDWINDOW);
			::SetWindowPlacement(hwnd, &g_beforeFullscreen);
			::SetWindowPos(hwnd, nullptr, 0, 0, 0, 0,
				SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
			g_fullscreen = false;
		}
	}

	void SaveWindowState(HWND hwnd)
	{
		const std::filesystem::path file = WindowFile();
		if (file.empty()) return;
		WINDOWPLACEMENT wp = {};
		wp.length = sizeof(wp);
		if (g_fullscreen) wp = g_beforeFullscreen;   // save the normal window, not the full screen one
		else if (!::GetWindowPlacement(hwnd, &wp)) return;
		const bool maximized = wp.showCmd == SW_SHOWMAXIMIZED || (wp.flags & WPF_RESTORETOMAXIMIZED) != 0;
		std::error_code ec;
		std::filesystem::create_directories(file.parent_path(), ec);
		std::ofstream out(file);
		if (out) out << wp.rcNormalPosition.left << ' ' << wp.rcNormalPosition.top << ' '
			<< wp.rcNormalPosition.right << ' ' << wp.rcNormalPosition.bottom << ' ' << (maximized ? 1 : 0) << '\n';
	}

	// true and fills 'wp' if a sensible saved window exists (and is still on a connected monitor)
	bool LoadWindowState(WINDOWPLACEMENT& wp)
	{
		const std::filesystem::path file = WindowFile();
		if (file.empty()) return false;
		std::ifstream in(file);
		long l = 0, t = 0, r = 0, b = 0;
		int maximized = 0;
		if (!(in >> l >> t >> r >> b >> maximized)) return false;
		if (r - l < 300 || b - t < 300 || r - l > 20000 || b - t > 20000) return false;
		RECT rc = { l, t, r, b };
		if (!::MonitorFromRect(&rc, MONITOR_DEFAULTTONULL)) return false;   // that monitor is gone
		wp = {};
		wp.length = sizeof(wp);
		wp.rcNormalPosition = rc;
		wp.showCmd = maximized ? SW_SHOWMAXIMIZED : SW_SHOWNORMAL;
		return true;
	}

	// ---- title bar text -------------------------------------------------------------------------
	std::wstring Widen(const std::string& utf8)
	{
		if (utf8.empty()) return L"";
		const int n = ::MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), static_cast<int>(utf8.size()), nullptr, 0);
		if (n <= 0) return L"Screech";
		std::wstring w(static_cast<size_t>(n), L'\0');
		::MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), static_cast<int>(utf8.size()), &w[0], n);
		return w;
	}

	// ---- the app icon -----------------------------------------------------------------------------
	// The real icon (app.ico, compiled into the .exe by Screech.rc) is used. MakeAppIcon below only
	// draws a simple stand-in vinyl record in case the resource is missing.
	HICON MakeAppIcon(int px)
	{
		if (px < 8) px = 8;
		BITMAPINFO bi = {};
		bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
		bi.bmiHeader.biWidth = px;
		bi.bmiHeader.biHeight = -px;   // top-down
		bi.bmiHeader.biPlanes = 1;
		bi.bmiHeader.biBitCount = 32;
		bi.bmiHeader.biCompression = BI_RGB;
		void* bits = nullptr;
		HDC dc = ::GetDC(nullptr);
		HBITMAP color = ::CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
		::ReleaseDC(nullptr, dc);
		if (!color || !bits) return nullptr;

		unsigned char* out = static_cast<unsigned char*>(bits);
		const int N = 4;   // 4x4 samples per pixel for smooth edges
		for (int y = 0; y < px; ++y)
			for (int x = 0; x < px; ++x)
			{
				float r = 0, g = 0, b = 0, a = 0;
				for (int sy = 0; sy < N; ++sy)
					for (int sx = 0; sx < N; ++sx)
					{
						const float u = (x + (sx + 0.5f) / N) / px;   // 0..1
						const float v = (y + (sy + 0.5f) / N) / px;
						// rounded square
						const float hx = std::max(0.0f, std::fabs(u - 0.5f) - (0.5f - 0.22f));
						const float hy = std::max(0.0f, std::fabs(v - 0.5f) - (0.5f - 0.22f));
						if (hx * hx + hy * hy > 0.22f * 0.22f) continue;   // outside: transparent
						const float g01 = (u + v) * 0.5f;
						float cr = 44 - 26 * g01, cg = 40 - 24 * g01, cb = 74 - 40 * g01;   // indigo gradient
						const float d = std::sqrt((u - 0.5f) * (u - 0.5f) + (v - 0.5f) * (v - 0.5f));
						if (d < 0.37f)
						{
							cr = 12; cg = 11; cb = 18;                                         // the record
							if (std::fabs(d - 0.30f) < 0.008f || std::fabs(d - 0.235f) < 0.008f) { cr = 52; cg = 49; cb = 74; }   // grooves
							if (d < 0.14f) { cr = 244; cg = 168; cb = 40; }                    // amber label
							if (d < 0.025f) { cr = 30; cg = 27; cb = 48; }                     // spindle hole
						}
						r += cr; g += cg; b += cb; a += 1.0f;
					}
				unsigned char* p = out + (static_cast<size_t>(y) * px + x) * 4;
				const float cov = a / static_cast<float>(N * N);
				p[0] = static_cast<unsigned char>(a > 0 ? b / a : 0);   // B
				p[1] = static_cast<unsigned char>(a > 0 ? g / a : 0);   // G
				p[2] = static_cast<unsigned char>(a > 0 ? r / a : 0);   // R
				p[3] = static_cast<unsigned char>(cov * 255.0f + 0.5f); // A
			}

		std::vector<unsigned char> maskBits(static_cast<size_t>(((px + 15) / 16) * 2) * px, 0);
		HBITMAP mask = ::CreateBitmap(px, px, 1, 1, maskBits.data());
		ICONINFO ii = {};
		ii.fIcon = TRUE;
		ii.hbmColor = color;
		ii.hbmMask = mask;
		HICON icon = ::CreateIconIndirect(&ii);
		::DeleteObject(color);
		if (mask) ::DeleteObject(mask);
		return icon;
	}

	// The icon from the .exe's resources, at the size Windows asks for; the drawn one if that fails.
	HICON LoadAppIcon(int w, int h)
	{
		HICON icon = static_cast<HICON>(::LoadImageW(::GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDI_APPICON),
			IMAGE_ICON, w, h, LR_DEFAULTCOLOR));
		return icon ? icon : MakeAppIcon(w);
	}

	LRESULT WINAPI WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam)
	{
		if (ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam))
			return true;

		switch (msg)
		{
		case WM_GETMINMAXINFO:
		{
			// Don't let the window get so small that the layout falls apart.
			// (Values are in pixels; scaled by the monitor's DPI.)
			float dpi = ImGui_ImplWin32_GetDpiScaleForHwnd(hWnd);
			MINMAXINFO* mm = reinterpret_cast<MINMAXINFO*>(lParam);
			mm->ptMinTrackSize.x = static_cast<LONG>(900 * dpi);
			mm->ptMinTrackSize.y = static_cast<LONG>(620 * dpi);
			return 0;
		}
		case WM_SIZE:
			if (wParam == SIZE_MINIMIZED) return 0;
			g_resizeW = LOWORD(lParam);
			g_resizeH = HIWORD(lParam);
			return 0;
		case WM_SYSCOMMAND:
			if ((wParam & 0xfff0) == SC_KEYMENU) return 0; // disable the Alt menu
			break;
		case WM_CLOSE:
			if (g_trayMode == 1)
			{
				g_hide = true;   // close button -> tray (the main loop closes the window)
				return 0;
			}
			SaveWindowState(hWnd);   // remember where the window was
			g_closed = true;         // a real close: the program ends
			break;                   // then let Windows destroy the window as usual
		case WM_DESTROY:
			return 0;                // (the main loop decides when the program ends)
		}
		return ::DefWindowProcW(hWnd, msg, wParam, lParam);
	}

	// A hidden window that is always there: it owns the tray icon and the media keys, so they keep
	// working while the main window does not exist.
	LRESULT WINAPI HostProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam)
	{
		if (msg == g_taskbarCreated && g_taskbarCreated != 0)
		{
			g_trayAdded = false;   // Explorer restarted: the main loop adds the icon again
			return 0;
		}
		switch (msg)
		{
		case WM_HOTKEY:
			if (wParam == 1) g_cmds.push_back(CMD_PLAYPAUSE);
			else if (wParam == 2) g_cmds.push_back(CMD_NEXT);
			else if (wParam == 3) g_cmds.push_back(CMD_PREV);
			else if (wParam == 4) g_cmds.push_back(CMD_PAUSE);
			return 0;
		case WM_TRAYICON:
			if (lParam == WM_LBUTTONUP || lParam == WM_LBUTTONDBLCLK)
				g_cmds.push_back(CMD_SHOW);
			else if (lParam == WM_RBUTTONUP)
			{
				HMENU menu = ::CreatePopupMenu();
				::AppendMenuW(menu, MF_STRING, CMD_SHOW, L"Open Screech");
				::AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
				::AppendMenuW(menu, MF_STRING, CMD_PLAYPAUSE, g_playing ? L"Pause" : L"Play");
				::AppendMenuW(menu, MF_STRING, CMD_NEXT, L"Next");
				::AppendMenuW(menu, MF_STRING, CMD_PREV, L"Previous");
				::AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
				::AppendMenuW(menu, MF_STRING, CMD_QUIT, L"Quit");
				POINT pt;
				::GetCursorPos(&pt);
				::SetForegroundWindow(hWnd);   // otherwise the menu does not close when you click elsewhere
				const int cmd = static_cast<int>(::TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, 0, hWnd, nullptr));
				::PostMessageW(hWnd, WM_NULL, 0, 0);
				::DestroyMenu(menu);
				if (cmd != 0) g_cmds.push_back(cmd);
			}
			return 0;
		}
		return ::DefWindowProcW(hWnd, msg, wParam, lParam);
	}

	// Paints the title bar in the player's colours and switches the minimise / maximise / close buttons to the
	// light or dark style. (Windows 11 shows the colours; older Windows still gets the dark / light style.)
	// The numbers are DWMWA_USE_IMMERSIVE_DARK_MODE (20, and 19 on older builds), DWMWA_BORDER_COLOR (34),
	// DWMWA_CAPTION_COLOR (35) and DWMWA_TEXT_COLOR (36).
	void ApplyTitleBar(HWND hwnd, unsigned int bg, unsigned int ink, bool dark)
	{
		static unsigned int lastBg = 0xFFFFFFFFu, lastInk = 0xFFFFFFFFu;
		static int lastDark = -1;
		static HWND lastWnd = nullptr;
		if (hwnd != lastWnd)   // a new window (after the tray): apply everything again
		{
			lastWnd = hwnd;
			lastBg = lastInk = 0xFFFFFFFFu;
			lastDark = -1;
		}
		const COLORREF cBg = bg & 0x00FFFFFFu;     // ImGui colours are 0xAABBGGRR, a COLORREF is 0x00BBGGRR
		const COLORREF cInk = ink & 0x00FFFFFFu;
		if (static_cast<int>(dark) != lastDark)
		{
			const BOOL on = dark ? TRUE : FALSE;
			::DwmSetWindowAttribute(hwnd, 20, &on, sizeof(on));
			::DwmSetWindowAttribute(hwnd, 19, &on, sizeof(on));
			lastDark = dark ? 1 : 0;
		}
		if (cBg != lastBg)
		{
			::DwmSetWindowAttribute(hwnd, 35, &cBg, sizeof(cBg));
			::DwmSetWindowAttribute(hwnd, 34, &cBg, sizeof(cBg));
			lastBg = cBg;
		}
		if (cInk != lastInk)
		{
			::DwmSetWindowAttribute(hwnd, 36, &cInk, sizeof(cInk));
			lastInk = cInk;
		}
	}

	// Adds / removes / updates the tray icon so it matches the tray setting and the song title.
	void SyncTray(HWND host, HICON icon, bool wanted, const std::wstring& tip)
	{
		static std::wstring lastTip;
		NOTIFYICONDATAW nid = {};
		nid.cbSize = sizeof(nid);
		nid.hWnd = host;
		nid.uID = 1;
		if (wanted && !g_trayAdded)
		{
			nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
			nid.uCallbackMessage = WM_TRAYICON;
			nid.hIcon = icon;
			wcsncpy_s(nid.szTip, tip.c_str(), _TRUNCATE);
			g_trayAdded = ::Shell_NotifyIconW(NIM_ADD, &nid) != FALSE;
			lastTip = tip;
		}
		else if (!wanted && g_trayAdded)
		{
			::Shell_NotifyIconW(NIM_DELETE, &nid);
			g_trayAdded = false;
		}
		else if (wanted && tip != lastTip)
		{
			nid.uFlags = NIF_TIP;
			wcsncpy_s(nid.szTip, tip.c_str(), _TRUNCATE);
			::Shell_NotifyIconW(NIM_MODIFY, &nid);
			lastTip = tip;
		}
	}

	// Full path of a font in C:\Windows\Fonts, or "" if it isn't there.
	std::string WindowsFont(const char* file)
	{
		char dir[MAX_PATH] = {};
		UINT n = ::GetWindowsDirectoryA(dir, MAX_PATH);
		if (n == 0 || n >= MAX_PATH) return "";
		return std::string(dir) + "\\Fonts\\" + file;
	}

	// The standard Windows "pick a folder" dialog. Returns an empty path if the user cancels.
	// This runs on its own thread (see FolderPicker below), never on the thread that draws the window.
	std::filesystem::path PickFolder(HWND owner)
	{
		std::filesystem::path result;
		const HRESULT init = ::CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);

		IFileOpenDialog* dialog = nullptr;
		if (SUCCEEDED(::CoCreateInstance(__uuidof(FileOpenDialog), nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog))) && dialog)
		{
			DWORD options = 0;
			dialog->GetOptions(&options);
			dialog->SetOptions(options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
			dialog->SetTitle(L"Choose the folder with your music");

			if (SUCCEEDED(dialog->Show(owner)))   // blocks this helper thread until the user picks or cancels
			{
				IShellItem* item = nullptr;
				if (SUCCEEDED(dialog->GetResult(&item)) && item)
				{
					PWSTR path = nullptr;
					if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)) && path)
					{
						result = path;
						::CoTaskMemFree(path);
					}
					item->Release();
				}
			}
			dialog->Release();
		}
		else
		{
			// Fallback: the older folder dialog, in case the modern one cannot be created
			wchar_t name[MAX_PATH] = {};
			BROWSEINFOW bi = {};
			bi.hwndOwner = owner;
			bi.pszDisplayName = name;
			bi.lpszTitle = L"Choose the folder with your music";
			bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
			if (PIDLIST_ABSOLUTE pidl = ::SHBrowseForFolderW(&bi))
			{
				wchar_t path[MAX_PATH] = {};
				if (::SHGetPathFromIDListW(pidl, path)) result = path;
				::CoTaskMemFree(pidl);
			}
		}

		if (SUCCEEDED(init)) ::CoUninitialize();
		return result;
	}

	// Opens the dialog on a helper thread so the main window keeps running (no "Not Responding").
	class FolderPicker
	{
	public:
		bool start(HWND owner)
		{
			if (busy_) return false;
			if (worker_.joinable()) worker_.join();
			busy_ = true;
			ready_ = false;
			worker_ = std::thread([this, owner]
				{
					std::filesystem::path p = PickFolder(owner);
					{
						std::lock_guard<std::mutex> lock(m_);
						result_ = std::move(p);
					}
					ready_ = true;
				});
			return true;
		}

		// True once the user has picked or cancelled; 'out' is empty when they cancelled.
		bool poll(std::filesystem::path& out)
		{
			if (!busy_ || !ready_) return false;
			if (worker_.joinable()) worker_.join();
			{
				std::lock_guard<std::mutex> lock(m_);
				out = std::move(result_);
				result_.clear();
			}
			busy_ = false;
			ready_ = false;
			return true;
		}

		void shutdown() { if (worker_.joinable()) worker_.join(); }
		bool busy() const { return busy_; }

	private:
		std::thread worker_;
		std::atomic<bool> ready_{ false };
		bool busy_ = false;   // only touched by the main thread
		std::mutex m_;
		std::filesystem::path result_;
	};
}

namespace
{
	// Loads cover art on a background thread (so the window never stutters), then turns it into
	// DirectX textures on the main thread. The UI asks for a file's cover every frame; the first
	// time it asks, the work is queued and "not ready" is returned. A few frames later it is ready.
	class CoverTextures : public CoverProvider
	{
	public:
		explicit CoverTextures(ID3D11Device* device) : device_(device)
		{
			worker_ = std::thread([this] { workerLoop(); });
		}
		~CoverTextures() override { shutdown(); }

		// The Screech logo: the PNG that Screech.rc built into the exe, made into a texture the first time it is asked for.
		bool logo(CoverImage& out) override
		{
			if (!logoSrv_ && !logoTried_)
			{
				logoTried_ = true;
				if (HRSRC res = ::FindResourceW(nullptr, MAKEINTRESOURCEW(IDR_LOGO), MAKEINTRESOURCEW(10)))   // (10 = RT_RCDATA)
				{
					const DWORD size = ::SizeofResource(nullptr, res);
					const void* data = ::LockResource(::LoadResource(nullptr, res));
					CoverPixels px;
					if (data && size > 0 && decodeImageBytes(static_cast<const unsigned char*>(data), size, 256, px))
						logoSrv_ = upload(px);
				}
			}
			if (!logoSrv_) return false;   // no logo in the exe: the top bar just shows the name
			out = CoverImage();
			out.texture = static_cast<uint64_t>(reinterpret_cast<uintptr_t>(logoSrv_));
			return true;
		}

		// UI thread
		bool get(const std::filesystem::path& file, CoverImage& out) override
		{
			const Key key = file.native();
			auto it = entries_.find(key);
			if (it == entries_.end())
			{
				entries_[key].lastUsed = frame_;
				{
					std::lock_guard<std::mutex> lock(mutex_);
					queue_.push_back(file);
				}
				wake_.notify_one();
				return false;
			}
			Entry& e = it->second;
			e.lastUsed = frame_;
			if (e.state != State::Ready) return false;
			out = e.image;
			return true;
		}

		// UI thread: has this file been tried and found to have no cover?
		bool failed(const std::filesystem::path& file) override
		{
			const auto it = entries_.find(file.native());
			return it != entries_.end() && it->second.state == State::None;
		}

		// UI thread: call once per frame before ImGui::NewFrame().
		void pump()
		{
			++frame_;

			// make textures from finished pictures (a couple per frame keeps scrolling smooth)
			for (int n = 0; n < 2; ++n)
			{
				Finished f;
				{
					std::lock_guard<std::mutex> lock(mutex_);
					if (finished_.empty()) break;
					f = std::move(finished_.front());
					finished_.pop_front();
				}
				auto it = entries_.find(f.key);
				if (it == entries_.end()) continue;
				Entry& e = it->second;
				ID3D11ShaderResourceView* srv = f.ok ? upload(f.pixels) : nullptr;
				if (!srv) { e.state = State::None; continue; }

				e.state = State::Ready;
				e.srv = srv;
				e.image.texture = static_cast<uint64_t>(reinterpret_cast<uintptr_t>(srv));
				// not square? show the middle square part
				const float w = static_cast<float>(f.pixels.width), h = static_cast<float>(f.pixels.height);
				if (w > h) { const float m = (1.0f - h / w) * 0.5f; e.image.u0 = m; e.image.u1 = 1.0f - m; }
				else if (h > w) { const float m = (1.0f - w / h) * 0.5f; e.image.v0 = m; e.image.v1 = 1.0f - m; }
				e.image.color = IM_COL32(f.pixels.avgR, f.pixels.avgG, f.pixels.avgB, 255);
			}

			evictOld();
		}

		void shutdown()
		{
			{
				std::lock_guard<std::mutex> lock(mutex_);
				stop_ = true;
			}
			wake_.notify_all();
			if (worker_.joinable()) worker_.join();
			for (auto& kv : entries_)
				if (kv.second.srv) { kv.second.srv->Release(); kv.second.srv = nullptr; }
			entries_.clear();
			if (logoSrv_) { logoSrv_->Release(); logoSrv_ = nullptr; }
		}

	private:
		ID3D11ShaderResourceView* logoSrv_ = nullptr;
		bool logoTried_ = false;
		using Key = std::filesystem::path::string_type;
		enum class State { Loading, Ready, None };   // None = this file has no (readable) cover
		struct Entry
		{
			State state = State::Loading;
			ID3D11ShaderResourceView* srv = nullptr;
			CoverImage image;
			uint64_t lastUsed = 0;
		};
		struct Finished
		{
			Key key;
			bool ok = false;
			CoverPixels pixels;
		};

		static constexpr size_t kMaxTextures = 96;   // keep this many covers on the GPU at most

		void workerLoop()
		{
			for (;;)
			{
				std::filesystem::path file;
				{
					std::unique_lock<std::mutex> lock(mutex_);
					wake_.wait(lock, [this] { return stop_ || !queue_.empty(); });
					if (stop_) return;
					file = std::move(queue_.back());   // newest request first: that's what is on screen now
					queue_.pop_back();
				}

				Finished f;
				f.key = file.native();
				try { f.ok = loadCoverPixels(file, 768, f.pixels); }
				catch (...) { f.ok = false; }

				std::lock_guard<std::mutex> lock(mutex_);
				finished_.push_back(std::move(f));
			}
		}

		// Builds the picture plus all its smaller versions (mipmaps) so it stays smooth when drawn small.
		ID3D11ShaderResourceView* upload(const CoverPixels& px)
		{
			std::vector<std::vector<unsigned char>> levels;
			std::vector<int> widths, heights;
			levels.push_back(px.rgba);
			widths.push_back(px.width);
			heights.push_back(px.height);

			while (widths.back() > 1 || heights.back() > 1)
			{
				const int w = widths.back(), h = heights.back();
				const int nw = std::max(1, w / 2), nh = std::max(1, h / 2);
				const std::vector<unsigned char>& src = levels.back();
				std::vector<unsigned char> next(static_cast<size_t>(nw) * nh * 4);
				for (int y = 0; y < nh; ++y)
				{
					for (int x = 0; x < nw; ++x)
					{
						unsigned sum[4] = { 0, 0, 0, 0 };
						for (int dy = 0; dy < 2; ++dy)
						{
							for (int dx = 0; dx < 2; ++dx)
							{
								const int sx = std::min(w - 1, x * 2 + dx), sy = std::min(h - 1, y * 2 + dy);
								const unsigned char* p = &src[(static_cast<size_t>(sy) * w + sx) * 4];
								for (int c = 0; c < 4; ++c) sum[c] += p[c];
							}
						}
						for (int c = 0; c < 4; ++c) next[(static_cast<size_t>(y) * nw + x) * 4 + c] = static_cast<unsigned char>(sum[c] / 4);
					}
				}
				levels.push_back(std::move(next));
				widths.push_back(nw);
				heights.push_back(nh);
			}

			std::vector<D3D11_SUBRESOURCE_DATA> init(levels.size());
			for (size_t i = 0; i < levels.size(); ++i)
			{
				init[i].pSysMem = levels[i].data();
				init[i].SysMemPitch = static_cast<UINT>(widths[i] * 4);
			}

			D3D11_TEXTURE2D_DESC desc = {};
			desc.Width = static_cast<UINT>(px.width);
			desc.Height = static_cast<UINT>(px.height);
			desc.MipLevels = static_cast<UINT>(levels.size());
			desc.ArraySize = 1;
			desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
			desc.SampleDesc.Count = 1;
			desc.Usage = D3D11_USAGE_IMMUTABLE;
			desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

			ID3D11Texture2D* texture = nullptr;
			if (FAILED(device_->CreateTexture2D(&desc, init.data(), &texture)) || !texture) return nullptr;
			ID3D11ShaderResourceView* srv = nullptr;
			device_->CreateShaderResourceView(texture, nullptr, &srv);
			texture->Release();
			return srv;
		}

		// If too many covers are loaded, drop the ones not drawn for a while.
		void evictOld()
		{
			size_t ready = 0;
			for (const auto& kv : entries_) if (kv.second.state == State::Ready) ++ready;
			if (ready <= kMaxTextures) return;

			std::vector<std::pair<uint64_t, Key>> candidates;
			for (const auto& kv : entries_)
				if (kv.second.state == State::Ready && kv.second.lastUsed + 2 < frame_)   // not used in the last frames
					candidates.emplace_back(kv.second.lastUsed, kv.first);
			std::sort(candidates.begin(), candidates.end());

			for (const auto& c : candidates)
			{
				if (ready <= kMaxTextures) break;
				auto it = entries_.find(c.second);
				if (it->second.srv) it->second.srv->Release();
				entries_.erase(it);   // asked for again later = loaded again
				--ready;
			}
		}

		ID3D11Device* device_;
		uint64_t frame_ = 0;
		std::unordered_map<Key, Entry> entries_;   // UI thread only

		std::mutex mutex_;                         // guards everything below
		std::condition_variable wake_;
		std::deque<std::filesystem::path> queue_;
		std::deque<Finished> finished_;
		bool stop_ = false;
		std::thread worker_;
	};
}

namespace
{
	// Runs what the media keys and the tray menu asked for. Sets show / quit for the main loop.
	void HandleCommands(PlayerUi& ui, bool& show, bool& quit)
	{
		const std::vector<int> cmds = std::move(g_cmds);
		g_cmds.clear();
		for (int c : cmds)
		{
			switch (c)
			{
			case CMD_SHOW:      show = true; break;
			case CMD_PLAYPAUSE: ui.mediaPlayPause(); break;
			case CMD_NEXT:      ui.mediaNext(); break;
			case CMD_PREV:      ui.mediaPrevious(); break;
			case CMD_PAUSE:     ui.mediaPause(); break;
			case CMD_QUIT:      quit = true; break;
			}
		}
	}

	std::wstring TrayTip(const PlayerUi& ui)
	{
		return Widen(ui.windowTitle());
	}

	// Gives memory back to Windows (the pages we are not using are moved out of the working set).
	void TrimMemory()
	{
		::SetProcessWorkingSetSize(::GetCurrentProcess(), static_cast<SIZE_T>(-1), static_cast<SIZE_T>(-1));
	}
}

int runGui(AudioPlayer& player, Playlist& playlist, const std::vector<Album>* albums, FolderLoader loader, GuiSettings* settings, const std::filesystem::path& initialFolder, SearchFn search, LyricsFn lyrics)
{
	ImGui_ImplWin32_EnableDpiAwareness();
	const HINSTANCE inst = ::GetModuleHandleW(nullptr);

	HICON bigIcon = LoadAppIcon(::GetSystemMetrics(SM_CXICON), ::GetSystemMetrics(SM_CYICON));
	HICON smallIcon = LoadAppIcon(::GetSystemMetrics(SM_CXSMICON), ::GetSystemMetrics(SM_CYSMICON));

	WNDCLASSEXW wc = {};
	wc.cbSize = sizeof(wc);
	wc.style = CS_CLASSDC;
	wc.lpfnWndProc = WndProc;
	wc.hInstance = inst;
	wc.hCursor = ::LoadCursorW(nullptr, MAKEINTRESOURCEW(32512)); // 32512 = IDC_ARROW
	wc.lpszClassName = L"MusicPlayerWindow";
	wc.hIcon = bigIcon;
	wc.hIconSm = smallIcon;
	::RegisterClassExW(&wc);

	// The hidden "host" window: owns the tray icon and the media keys, lives as long as the program.
	WNDCLASSEXW hc = {};
	hc.cbSize = sizeof(hc);
	hc.lpfnWndProc = HostProc;
	hc.hInstance = inst;
	hc.lpszClassName = L"ScreechHost";
	::RegisterClassExW(&hc);
	g_taskbarCreated = ::RegisterWindowMessageW(L"TaskbarCreated");
	HWND host = ::CreateWindowExW(WS_EX_TOOLWINDOW, hc.lpszClassName, L"Screech", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, inst, nullptr);
	// media keys work even when another program is in front (ignored if some other program owns them)
	::RegisterHotKey(host, 1, MOD_NOREPEAT, VK_MEDIA_PLAY_PAUSE);
	::RegisterHotKey(host, 2, MOD_NOREPEAT, VK_MEDIA_NEXT_TRACK);
	::RegisterHotKey(host, 3, MOD_NOREPEAT, VK_MEDIA_PREV_TRACK);
	::RegisterHotKey(host, 4, MOD_NOREPEAT, VK_MEDIA_STOP);

	// The player's state lives here, outside the window, so the music and the settings
	// survive while the window is hidden in the tray.
	PlayerUi ui(player, playlist);
	ui.setAlbums(albums);
	ui.setFolderLoader(std::move(loader));
	ui.setSearch(std::move(search));
	ui.setLyrics(std::move(lyrics));
	if (!initialFolder.empty())
		ui.folderChosen(initialFolder);   // the window opens at once; the songs load in the background
	if (settings)
	{
		ui.setDark(settings->dark, true);          // start in the saved theme, without the fade
		player.setVolume(settings->volume);        // and at the saved volume
		ui.setTrayMode(settings->trayMode);
	}
	g_trayMode = ui.trayMode();

	int result = 0;
	bool quit = false;

	// ---- the window: opens, runs until it is closed or hidden. Returns 0 = quit, 1 = hidden to the tray, -1 = error
	auto runWindow = [&]() -> int
		{
			g_hide = false;
			g_closed = false;
			g_fullscreen = false;
			g_occluded = false;
			g_resizeW = g_resizeH = 0;

			const float dpi = ImGui_ImplWin32_GetDpiScaleForMonitor(::MonitorFromPoint(POINT{ 0, 0 }, MONITOR_DEFAULTTOPRIMARY));
			HWND hwnd = ::CreateWindowW(wc.lpszClassName, L"Screech", WS_OVERLAPPEDWINDOW,
				100, 100, static_cast<int>(1280 * dpi), static_cast<int>(800 * dpi),
				nullptr, nullptr, inst, nullptr);

			ApplyTitleBar(hwnd, ui.chromeBg(), ui.chromeInk(), ui.isDark());   // before the window is shown, so it never flashes white

			if (!CreateDevice(hwnd))
			{
				CleanupDevice();
				::DestroyWindow(hwnd);
				return -1;
			}

			WINDOWPLACEMENT saved = {};
			if (LoadWindowState(saved))
				::SetWindowPlacement(hwnd, &saved);   // last size, position and maximised state
			else
				::ShowWindow(hwnd, SW_SHOWDEFAULT);
			::UpdateWindow(hwnd);
			::SetForegroundWindow(hwnd);

			IMGUI_CHECKVERSION();
			ImGui::CreateContext();
			ImGuiIO& io = ImGui::GetIO();
			io.IniFilename = nullptr;                 // don't write imgui.ini next to the exe
			ImGui::StyleColorsLight();

			ImGui_ImplWin32_Init(hwnd);
			ImGui_ImplDX11_Init(g_device, g_context);

			// Fonts: these ship with Windows. Any that are missing fall back to ImGui's built-in font.
			UiFontFiles files;
			files.regular = WindowsFont("segoeui.ttf");
			files.bold = WindowsFont("segoeuib.ttf");
			files.black = WindowsFont("seguibl.ttf");
			files.mono = WindowsFont("consola.ttf");
			files.indic = WindowsFont("Nirmala.ttf");   // Devanagari etc. (Hindi song names)
			UiFonts fonts;
			LoadUiFonts(fonts, dpi, files);

			CoverTextures covers(g_device);
			ui.setFonts(fonts, dpi);
			ui.setCoverProvider(&covers);

			FolderPicker picker;
			std::string lastTitle;
			const float clear[4] = { 0.96f, 0.95f, 0.99f, 1.0f };
			int outcome = 0;
			while (true)
			{
				MSG msg;
				bool gotQuit = false;
				while (::PeekMessageW(&msg, nullptr, 0U, 0U, PM_REMOVE))
				{
					::TranslateMessage(&msg);
					::DispatchMessageW(&msg);
					if (msg.message == WM_QUIT) gotQuit = true;
				}
				if (gotQuit || g_closed) { outcome = 0; break; }

				// media keys / tray menu
				bool show = false;
				bool quitCmd = false;
				HandleCommands(ui, show, quitCmd);
				if (quitCmd) { outcome = 0; SaveWindowState(hwnd); break; }
				if (show)
				{
					::ShowWindow(hwnd, SW_RESTORE);
					::SetForegroundWindow(hwnd);
				}

				// the close button asked for the tray (not while the folder dialog is open)
				if (g_hide)
				{
					g_hide = false;
					if (picker.busy()) { ::ShowWindow(hwnd, SW_RESTORE); }
					else { SaveWindowState(hwnd); outcome = 1; break; }
				}

				// Keep the music going even when nothing is being drawn (window minimised or hidden):
				// this is what starts the next song when the current one ends.
				ui.update();
				if (ui.takeFullscreenToggle())
				{
					ToggleFullscreen(hwnd);
					ui.setFullscreen(g_fullscreen);
				}
				g_trayMode = ui.trayMode();
				g_playing = ui.isPlayingNow();
				ApplyTitleBar(hwnd, ui.chromeBg(), ui.chromeInk(), ui.isDark());   // follows the light / dark fade

				// window title = the current song (also visible on the taskbar while minimised); same text for the tray
				{
					const std::string title = ui.windowTitle();
					if (title != lastTitle)
					{
						lastTitle = title;
						::SetWindowTextW(hwnd, Widen(title).c_str());
					}
				}
				SyncTray(host, smallIcon, g_trayMode != 0, TrayTip(ui));

				// Don't burn CPU while the window is hidden or minimised
				if (g_occluded && g_swapChain->Present(0, DXGI_PRESENT_TEST) == DXGI_STATUS_OCCLUDED)
				{
					::Sleep(10);
					continue;
				}
				g_occluded = false;

				if (g_resizeW != 0 && g_resizeH != 0)
				{
					CleanupRenderTarget();
					g_swapChain->ResizeBuffers(0, g_resizeW, g_resizeH, DXGI_FORMAT_UNKNOWN, 0);
					g_resizeW = g_resizeH = 0;
					CreateRenderTarget();
				}

				covers.pump();   // turn finished cover pictures into textures

				ImGui_ImplDX11_NewFrame();
				ImGui_ImplWin32_NewFrame();
				ImGui::NewFrame();

				ui.draw();

				ImGui::Render();
				g_context->OMSetRenderTargets(1, &g_renderTarget, nullptr);
				g_context->ClearRenderTargetView(g_renderTarget, clear);
				ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());

				HRESULT hr = g_swapChain->Present(1, 0);   // 1 = wait for vsync
				g_occluded = (hr == DXGI_STATUS_OCCLUDED);

				// "Choose folder..." was clicked: the system dialog must open between frames, not during one
				if (ui.takeFolderRequest()) picker.start(hwnd);

				// the dialog runs on its own thread; when it is closed, load the folder it returned
				std::filesystem::path folder;
				if (picker.poll(folder) && !folder.empty()) ui.folderChosen(folder);
			}

			// Tear everything down, so nothing stays in memory while the window is hidden.
			picker.shutdown();
			ui.detachWindow();   // PlayerUi must not keep pointers to the fonts and covers we are about to free
			covers.shutdown();   // stop the loader thread and free the textures before the device goes away
			ImGui_ImplDX11_Shutdown();
			ImGui_ImplWin32_Shutdown();
			ImGui::DestroyContext();

			CleanupDevice();
			if (!g_closed) ::DestroyWindow(hwnd);   // (after a normal close, Windows already did)
			return outcome;
		};

	// ---- the tray: no window, no DirectX, no ImGui. Only the music, the tray icon and the media keys.
	// Returns true if the window should open again, false to quit.
	auto runTray = [&]() -> bool
		{
			SyncTray(host, smallIcon, true, TrayTip(ui));
			TrimMemory();
			::SetTimer(host, 1, 150, nullptr);   // wakes us a few times a second to start the next song
			bool show = false;
			int ticks = 0;
			std::string lastTitle = ui.windowTitle();
			while (!quit && !show)
			{
				MSG msg;
				const BOOL r = ::GetMessageW(&msg, nullptr, 0U, 0U);   // sleeps until something happens: no CPU
				if (r <= 0) { quit = true; break; }
				::TranslateMessage(&msg);
				::DispatchMessageW(&msg);

				HandleCommands(ui, show, quit);
				ui.update();
				g_playing = ui.isPlayingNow();
				const std::string title = ui.windowTitle();
				if (title != lastTitle)
				{
					lastTitle = title;
					SyncTray(host, smallIcon, true, TrayTip(ui));
				}
				if (msg.message == WM_TIMER && ++ticks == 30) TrimMemory();   // once more, after the drivers let go
			}
			::KillTimer(host, 1);
			return show;
		};

	bool show = true;
	while (!quit)
	{
		if (show)
		{
			const int r = runWindow();
			if (r < 0) { result = 1; break; }
			if (r == 0) quit = true;
			else show = false;
		}
		else
			show = runTray();
	}

	if (settings)
	{
		settings->dark = ui.isDark();              // hand the final theme, volume and tray setting back to the caller
		settings->volume = player.getVolume();
		settings->trayMode = ui.trayMode();
	}

	SyncTray(host, smallIcon, false, L"");
	::UnregisterHotKey(host, 1);
	::UnregisterHotKey(host, 2);
	::UnregisterHotKey(host, 3);
	::UnregisterHotKey(host, 4);
	::DestroyWindow(host);
	::UnregisterClassW(hc.lpszClassName, inst);
	::UnregisterClassW(wc.lpszClassName, inst);
	if (bigIcon) ::DestroyIcon(bigIcon);
	if (smallIcon) ::DestroyIcon(smallIcon);
	return result;
}