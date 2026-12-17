#include "Settings.h"

static std::filesystem::path settingsFile()
{
	char* buf = nullptr;
	size_t len = 0;
	_dupenv_s(&buf, &len, "APPDATA");
	if (!buf) return "";
	std::filesystem::path file = std::filesystem::path(buf) / "Screech" / "settings.txt";
	free(buf);
	return file;
}
Settings loadSettings()
{
	Settings s;
	std::string line;
	auto file = settingsFile();
	if (file.empty()) return s;
	std::ifstream in(file);
	if (!in) return s;
	while (std::getline(in, line))
	{
		size_t eq = line.find("=");
		if (eq == std::string::npos) continue;

		std::string key = line.substr(0, eq);
		std::string value = line.substr(eq + 1);
		if (key == "folder") s.lastFolder = value;
		else if (key == "volume")
		{
			try
			{
				s.volume = std::stof(value);
			}
			catch (...) {}
		}
		else if (key == "dark") s.dark = (value == "1");
		else if (key == "tray") s.trayMode = (value == "1");
	}
	s.volume = std::clamp(s.volume, 0.0f, 1.0f);
	return s;
}

void saveSettings(const Settings& s)
{
	auto file = settingsFile();
	if (file.empty()) return;
	std::error_code ec;
	std::filesystem::create_directories(file.parent_path(), ec);
	std::ofstream out(file);
	if (!out) return;
	out << "folder=" << s.lastFolder.string() << "\n";
	out << "volume=" << s.volume << "\n";
	out << "dark=" << (s.dark ? 1:0) << "\n";
	out << "tray=" << (s.trayMode ? 1:0) << "\n";

}

std::filesystem::path defaultMusicFolder()
{
	PWSTR raw = nullptr;
	std::filesystem::path result;
	if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Music, 0, nullptr, &raw)) && raw)
		result = raw;                 // raw is a wide string (wchar_t*), and path accepts that directly
	CoTaskMemFree(raw);               // Windows allocated it, so Windows' own free is needed
	return result;                    // empty path if anything failed
}