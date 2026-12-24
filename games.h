#pragma once
#include <objidl.h>
#include <gdiplus.h>
#include <tlhelp32.h>

struct GameEntry {
 S name, exe, dir, appId;
 bool demo = false, addCard = false;
 COLORREF color = RGB(126, 179, 237);
 HICON icon = nullptr;
 Gdiplus::Image* art = nullptr;
};

inline std::vector<GameEntry> gameList;
inline bool gameBoost = true;
inline bool musicPlaying = false;
inline S gameNotice;
inline S currentMusicPath;

inline S appDataDir() {
 wchar_t local[MAX_PATH]{};
 if (!SHGetSpecialFolderPathW(nullptr, local, CSIDL_LOCAL_APPDATA, TRUE)) return {};
 S d = join(local, L"DriveX");
 CreateDirectoryW(d.c_str(), nullptr);
 return d;
}

inline S gamesConfigPath() {
 S d = appDataDir();
 return d.empty() ? S{} : join(d, L"games.txt");
}

inline S gameLogosConfigPath() {
 S d = appDataDir();
 return d.empty() ? S{} : join(d, L"game_logos.txt");
}

inline S exeDirPath() {
 wchar_t buf[MAX_PATH]{};
 GetModuleFileNameW(nullptr, buf, MAX_PATH);
 PathRemoveFileSpecW(buf);
 return buf;
}

inline S findAssetFile(const wchar_t* fileName) {
 S d = appDataDir();
 if (!d.empty()) {
  S p = join(d, fileName);
  if (PathFileExistsW(p.c_str())) return p;
 }
 S localAsset = join(join(exeDirPath(), L"assets"), fileName);
 if (PathFileExistsW(localAsset.c_str())) return localAsset;
 return {};
}

inline void stopGameMusic() {
 if (!musicPlaying) return;
 PlaySoundW(nullptr, nullptr, 0);
 mciSendStringW(L"close dxmusic", nullptr, 0, nullptr);
 musicPlaying = false;
 currentMusicPath.clear();
}

inline void playGameMusicFor(const S& gameName) {
 S track;
 S d = appDataDir();
 if (!d.empty() && !gameName.empty()) {
  S mp3 = join(d, gameName + L".mp3");
  S wav = join(d, gameName + L".wav");
  if (PathFileExistsW(mp3.c_str())) track = mp3;
  else if (PathFileExistsW(wav.c_str())) track = wav;
 }
 if (track.empty() && (StrStrIW(gameName.c_str(), L"Spider-Man") || StrStrIW(gameName.c_str(), L"Spiderman")))
  track = findAssetFile(L"spiderman_theme.wav");
 if (track.empty()) track = findAssetFile(L"spiderman_theme.wav");
 if (track.empty()) { stopGameMusic(); return; }
 if (musicPlaying && _wcsicmp(currentMusicPath.c_str(), track.c_str()) == 0) return;

 stopGameMusic();
 currentMusicPath = track;
 const wchar_t* ext = PathFindExtensionW(track.c_str());
 if (ext && _wcsicmp(ext, L".wav") == 0) {
  PlaySoundW(track.c_str(), nullptr, SND_FILENAME | SND_ASYNC | SND_LOOP | SND_NODEFAULT);
  musicPlaying = true;
 } else {
  S cmd = L"open \"" + track + L"\" type mpegvideo alias dxmusic";
  if (mciSendStringW(cmd.c_str(), nullptr, 0, nullptr) == 0) {
   mciSendStringW(L"play dxmusic repeat", nullptr, 0, nullptr);
   musicPlaying = true;
  }
 }
}

inline S findCustomLogo(const S& exePath, const S& name) {
 S cfg = gameLogosConfigPath();
 if (cfg.empty()) return {};
 std::wifstream in(cfg);
 S line;
 while (std::getline(in, line)) {
  if (!line.empty() && line.back() == L'\r') line.pop_back();
  size_t bar = line.find(L'|');
  if (bar == S::npos) continue;
  S key = line.substr(0, bar), val = line.substr(bar + 1);
  if ((_wcsicmp(key.c_str(), exePath.c_str()) == 0 || _wcsicmp(key.c_str(), name.c_str()) == 0) && PathFileExistsW(val.c_str()))
   return val;
 }
 return {};
}

inline void saveCustomLogo(const S& key, const S& logoPath) {
 S cfg = gameLogosConfigPath();
 if (cfg.empty() || key.empty() || logoPath.empty()) return;
 std::vector<S> lines;
 std::wifstream in(cfg);
 S line;
 while (std::getline(in, line)) {
  if (!line.empty() && line.back() == L'\r') line.pop_back();
  size_t bar = line.find(L'|');
  if (bar != S::npos && _wcsicmp(line.substr(0, bar).c_str(), key.c_str()) != 0) lines.push_back(line);
 }
 lines.push_back(key + L"|" + logoPath);
 std::wofstream out(cfg, std::ios::trunc);
 for (auto& l : lines) out << l << L"\n";
}

inline S pickCustomLogoFile(HWND owner) {
 wchar_t buf[MAX_PATH]{};
 OPENFILENAMEW ofn{};
 ofn.lStructSize = sizeof(ofn);
 ofn.hwndOwner = owner;
 ofn.lpstrFilter = L"Images & Icons (*.png;*.jpg;*.jpeg;*.bmp;*.ico)\0*.png;*.jpg;*.jpeg;*.bmp;*.ico\0All Files (*.*)\0*.*\0";
 ofn.lpstrFile = buf;
 ofn.nMaxFile = MAX_PATH;
 ofn.lpstrTitle = L"Choose custom game cover / logo";
 ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
 return GetOpenFileNameW(&ofn) ? S(buf) : S{};
}

inline void clearGameList() {
 for (auto& g : gameList) {
  if (g.icon) { DestroyIcon(g.icon); g.icon = nullptr; }
  if (g.art) { delete g.art; g.art = nullptr; }
 }
 gameList.clear();
}

inline S freeRamText() {
 MEMORYSTATUSEX ms{ sizeof(ms) };
 if (!GlobalMemoryStatusEx(&ms)) return L"";
 wchar_t buf[64]{};
 StrFormatByteSizeW(ms.ullAvailPhys, buf, 64);
 return S(L"Free RAM: ") + buf;
}

inline bool isIgnoredGameExe(const S& fname) {
 static const wchar_t* skip[] = {
  L"unins", L"setup", L"install", L"vcredist", L"dxsetup", L"redist",
  L"crash", L"ue4prereq", L"unitycrash", L"cleanup", L"touchup", L"dotnet",
  L"updater", L"helper", L"report"
 };
 for (auto* s : skip) if (StrStrIW(fname.c_str(), s)) return true;
 return false;
}

inline S gameDisplayName(const S& pathOrName) {
 const wchar_t* fn = PathFindFileNameW(pathOrName.c_str());
 S s = fn ? fn : pathOrName;
 size_t dot = s.find_last_of(L'.');
 if (dot != S::npos) s = s.substr(0, dot);
 return s;
}

inline HICON loadIconFromFile(const S& path, int idx = 0) {
 if (path.empty() || !PathFileExistsW(path.c_str())) return nullptr;
 const wchar_t* ext = PathFindExtensionW(path.c_str());
 if (ext && _wcsicmp(ext, L".ico") == 0) {
  HICON h = (HICON)LoadImageW(nullptr, path.c_str(), IMAGE_ICON, 96, 96, LR_LOADFROMFILE);
  if (h) return h;
 }
 HICON large = nullptr;
 if (ExtractIconExW(path.c_str(), idx, &large, nullptr, 1) > 0 && large) return large;
 SHFILEINFOW sfi{};
 if (SHGetFileInfoW(path.c_str(), 0, &sfi, sizeof(sfi), SHGFI_ICON | SHGFI_LARGEICON) && sfi.hIcon) return sfi.hIcon;
 return nullptr;
}

inline S extractSteamAppIdFromUrl(const S& url) {
 const wchar_t* p = StrStrIW(url.c_str(), L"steam://rungameid/");
 if (!p) p = StrStrIW(url.c_str(), L"steam://launch/");
 if (!p) return {};
 p = wcschr(p, L'/');
 while (p && *p == L'/') ++p;
 if (p) p = wcschr(p, L'/');
 if (!p) return {};
 ++p;
 S id;
 while (*p >= L'0' && *p <= L'9') id += *p++;
 return id;
}

inline Gdiplus::Image* findSteamArt(const S& appId) {
 if (appId.empty()) return nullptr;
 static const wchar_t* roots[] = {
  L"C:\\Program Files (x86)\\Steam\\appcache\\librarycache",
  L"C:\\Program Files\\Steam\\appcache\\librarycache"
 };
 for (auto* r : roots) {
  if (!PathIsDirectoryW(r)) continue;
  S base = join(r, appId);
  S candidates[] = {
   join(base, L"library_hero.jpg"),
   join(base, L"header.jpg"),
   join(base, L"library_600x900.jpg"),
   join(base, L"library_capsule.jpg"),
   join(r, appId + L"_library_hero.jpg"),
   join(r, appId + L"_header.jpg"),
   join(r, appId + L"_library_600x900.jpg"),
   join(r, appId + L"_icon.jpg")
  };
  for (auto& c : candidates) {
   if (PathFileExistsW(c.c_str())) {
    Gdiplus::Image* img = Gdiplus::Image::FromFile(c.c_str());
    if (img && img->GetLastStatus() == Gdiplus::Ok) return img;
    delete img;
   }
  }
 }
 return nullptr;
}

inline void populateGameVisual(GameEntry& e, const S& fallbackExe = L"") {
 S customLogo = findCustomLogo(e.exe, e.name);
 if (!customLogo.empty()) {
  Gdiplus::Image* img = Gdiplus::Image::FromFile(customLogo.c_str());
  if (img && img->GetLastStatus() == Gdiplus::Ok) e.art = img;
  else delete img;
  if (!e.art) e.icon = loadIconFromFile(customLogo, 0);
  if (e.art || e.icon) return;
 }
 if (StrStrIW(e.name.c_str(), L"Spider-Man") || StrStrIW(e.name.c_str(), L"Spiderman")) {
  S sp = findAssetFile(L"spiderman2_cover.jpg");
  if (!sp.empty()) {
   Gdiplus::Image* img = Gdiplus::Image::FromFile(sp.c_str());
   if (img && img->GetLastStatus() == Gdiplus::Ok) e.art = img;
   else delete img;
  }
 }
 if (e.appId.empty() && e.exe.find(L"steam://") != S::npos)
  e.appId = extractSteamAppIdFromUrl(e.exe);

 if (StrStrIW(e.exe.c_str(), L".url")) {
  wchar_t url[512]{}, iconFile[MAX_PATH]{};
  GetPrivateProfileStringW(L"InternetShortcut", L"URL", L"", url, 512, e.exe.c_str());
  if (e.appId.empty()) e.appId = extractSteamAppIdFromUrl(url);
  GetPrivateProfileStringW(L"InternetShortcut", L"IconFile", L"", iconFile, MAX_PATH, e.exe.c_str());
  int iconIdx = GetPrivateProfileIntW(L"InternetShortcut", L"IconIndex", 0, e.exe.c_str());
  if (iconFile[0]) e.icon = loadIconFromFile(iconFile, iconIdx);
 }
 if (!e.art && !e.appId.empty()) e.art = findSteamArt(e.appId);
 if (!e.icon && e.exe.find(L"://") == S::npos) e.icon = loadIconFromFile(e.exe, 0);
 if (!e.icon && !fallbackExe.empty()) e.icon = loadIconFromFile(fallbackExe, 0);
}

inline void addDetectedGame(const S& exePath, const S& customName = L"", const S& appId = L"", const S& fallbackExe = L"") {
 if (exePath.empty()) return;
 bool isUri = exePath.find(L"://") != S::npos;
 if (!isUri && !PathFileExistsW(exePath.c_str())) return;
 S display = customName.empty() ? gameDisplayName(exePath) : customName;
 for (auto& g : gameList) {
  if (_wcsicmp(g.exe.c_str(), exePath.c_str()) == 0 || _wcsicmp(g.name.c_str(), display.c_str()) == 0) return;
 }
 static const COLORREF palette[] = {
  RGB(255,175,96), RGB(126,179,237), RGB(251,91,70), RGB(110,207,168), RGB(223,217,184)
 };
 GameEntry e;
 e.exe = exePath;
 e.appId = appId;
 if (!isUri) {
  wchar_t dirBuf[MAX_PATH]{};
  lstrcpynW(dirBuf, exePath.c_str(), MAX_PATH);
  PathRemoveFileSpecW(dirBuf);
  e.dir = dirBuf;
 }
 e.name = display;
 e.color = palette[gameList.size() % 5];
 populateGameVisual(e, fallbackExe);
 gameList.push_back(std::move(e));
}

inline S pickBestExeInFolder(const S& fullPath, const S& folderName) {
 WIN32_FIND_DATAW gd{};
 HANDLE gh = FindFirstFileW(join(fullPath, L"*.exe").c_str(), &gd);
 S bestExe;
 ULONGLONG bestSize = 0;
 bool matchedFolder = false;
 if (gh != INVALID_HANDLE_VALUE) {
  do {
   if (gd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
   S fn = gd.cFileName;
   if (isIgnoredGameExe(fn)) continue;
   ULONGLONG sz = (ULONGLONG(gd.nFileSizeHigh) << 32) | gd.nFileSizeLow;
   bool match = StrStrIW(fn.c_str(), folderName.c_str()) != nullptr;
   if ((match && !matchedFolder) || (match == matchedFolder && sz > bestSize)) {
    bestExe = join(fullPath, fn);
    bestSize = sz;
    matchedFolder = match;
   }
  } while (FindNextFileW(gh, &gd));
  FindClose(gh);
 }
 return bestExe;
}

inline void scanGameFolder(const S& folder) {
 if (folder.empty() || !PathIsDirectoryW(folder.c_str())) return;
 WIN32_FIND_DATAW fd{};
 HANDLE h = FindFirstFileW(join(folder, L"*").c_str(), &fd);
 if (h == INVALID_HANDLE_VALUE) return;
 do {
  S n = fd.cFileName;
  if (n == L"." || n == L"..") continue;
  S fullPath = join(folder, n);
  if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
   S bestExe = pickBestExeInFolder(fullPath, n);
   if (!bestExe.empty()) addDetectedGame(bestExe, n);
  } else {
   const wchar_t* ext = PathFindExtensionW(n.c_str());
   if (ext && (_wcsicmp(ext, L".exe") == 0 || _wcsicmp(ext, L".lnk") == 0 || _wcsicmp(ext, L".url") == 0) && !isIgnoredGameExe(n))
    addDetectedGame(fullPath);
  }
 } while (FindNextFileW(h, &fd) && gameList.size() < 40);
 FindClose(h);
}

inline S extractAcfField(const std::string& text, const char* key) {
 std::string pat = std::string("\"") + key + "\"";
 size_t p = text.find(pat);
 if (p == std::string::npos) return {};
 p = text.find('"', p + pat.size());
 if (p == std::string::npos) return {};
 size_t q = text.find('"', p + 1);
 if (q == std::string::npos) return {};
 std::string val = text.substr(p + 1, q - p - 1);
 int len = MultiByteToWideChar(CP_UTF8, 0, val.c_str(), int(val.size()), nullptr, 0);
 S w(len, 0);
 MultiByteToWideChar(CP_UTF8, 0, val.c_str(), int(val.size()), &w[0], len);
 return w;
}

inline void scanSteamApps(const S& steamApps) {
 if (steamApps.empty() || !PathIsDirectoryW(steamApps.c_str())) return;
 WIN32_FIND_DATAW fd{};
 HANDLE h = FindFirstFileW(join(steamApps, L"appmanifest_*.acf").c_str(), &fd);
 if (h == INVALID_HANDLE_VALUE) return;
 do {
  std::ifstream in(join(steamApps, fd.cFileName), std::ios::binary);
  if (!in) continue;
  std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  S appid = extractAcfField(content, "appid");
  S name = extractAcfField(content, "name");
  S installDir = extractAcfField(content, "installdir");
  if (appid.empty() || name.empty() || appid == L"228980") continue;
  S fallbackExe = installDir.empty() ? S{} : pickBestExeInFolder(join(join(steamApps, L"common"), installDir), installDir);
  addDetectedGame(L"steam://rungameid/" + appid, name, appid, fallbackExe);
 } while (FindNextFileW(h, &fd) && gameList.size() < 40);
 FindClose(h);
}

inline void scanDesktopGameUrls(int csidl) {
 wchar_t desk[MAX_PATH]{};
 if (!SHGetSpecialFolderPathW(nullptr, desk, csidl, FALSE)) return;
 WIN32_FIND_DATAW fd{};
 HANDLE h = FindFirstFileW(join(desk, L"*.url").c_str(), &fd);
 if (h == INVALID_HANDLE_VALUE) return;
 do {
  S p = join(desk, fd.cFileName);
  wchar_t url[512]{};
  GetPrivateProfileStringW(L"InternetShortcut", L"URL", L"", url, 512, p.c_str());
  if (StrStrIW(url, L"steam://") || StrStrIW(url, L"com.epicgames.launcher://") ||
      StrStrIW(url, L"uplay://") || StrStrIW(url, L"battlenet://")) {
   addDetectedGame(p, gameDisplayName(fd.cFileName));
  }
 } while (FindNextFileW(h, &fd) && gameList.size() < 40);
 FindClose(h);
}

inline void saveCustomGame(const S& exePath) {
 S cfg = gamesConfigPath();
 if (cfg.empty()) return;
 std::vector<S> lines;
 std::wifstream in(cfg);
 S line;
 while (std::getline(in, line)) {
  if (!line.empty() && line.back() == L'\r') line.pop_back();
  if (!line.empty() && _wcsicmp(line.c_str(), exePath.c_str()) != 0) lines.push_back(line);
 }
 lines.push_back(exePath);
 std::wofstream out(cfg, std::ios::trunc);
 for (auto& l : lines) out << l << L"\n";
}

inline S pickAnyGameFile(HWND owner) {
 wchar_t buf[MAX_PATH]{};
 OPENFILENAMEW ofn{};
 ofn.lStructSize = sizeof(ofn);
 ofn.hwndOwner = owner;
 ofn.lpstrFilter = L"Games & Shortcuts (*.exe;*.url;*.lnk)\0*.exe;*.url;*.lnk\0All Files (*.*)\0*.*\0";
 ofn.lpstrFile = buf;
 ofn.nMaxFile = MAX_PATH;
 ofn.lpstrTitle = L"Select a game (.exe, .url, or .lnk)";
 ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_NODEREFERENCELINKS;
 return GetOpenFileNameW(&ofn) ? S(buf) : S{};
}

inline void scanGames(const std::vector<S>& usbDrives, const S& currentRoot) {
 clearGameList();
 S cfg = gamesConfigPath();
 if (!cfg.empty()) {
  std::wifstream in(cfg);
  S line;
  while (std::getline(in, line)) {
   if (!line.empty() && line.back() == L'\r') line.pop_back();
   if (!line.empty()) addDetectedGame(line);
  }
 }
 if (!currentRoot.empty()) {
  scanGameFolder(join(currentRoot, L"Games"));
  scanSteamApps(join(currentRoot, L"SteamLibrary\\steamapps"));
 }
 for (auto& d : usbDrives) {
  scanGameFolder(join(d, L"Games"));
  scanSteamApps(join(d, L"SteamLibrary\\steamapps"));
 }
 scanSteamApps(L"C:\\Program Files (x86)\\Steam\\steamapps");
 scanSteamApps(L"C:\\Program Files\\Steam\\steamapps");
 scanGameFolder(L"C:\\Games");
 scanGameFolder(L"D:\\Games");
 scanGameFolder(L"C:\\Program Files\\Epic Games");
 scanDesktopGameUrls(CSIDL_DESKTOPDIRECTORY);
 scanDesktopGameUrls(CSIDL_COMMON_DESKTOPDIRECTORY);

 if (gameList.empty()) {
  const wchar_t* demos[] = { L"APEX 86", L"LUNAR", L"ROAR", L"GROVE", L"BLOCK 9" };
  const COLORREF colors[] = { RGB(255,175,96), RGB(126,179,237), RGB(251,91,70), RGB(110,207,168), RGB(223,217,184) };
  for (int i = 0; i < 5; i++) {
   GameEntry e;
   e.name = demos[i];
   e.demo = true;
   e.color = colors[i];
   gameList.push_back(std::move(e));
  }
 } else if (gameList.size() == 1) {
  GameEntry add;
  add.name = L"+ Add Game";
  add.addCard = true;
  add.color = RGB(56, 65, 82);
  gameList.push_back(std::move(add));
 }
}

inline bool isProtectedProcess(const wchar_t* exeBase, bool keepLauncher) {
 static const wchar_t* protectedNames[] = {
  L"explorer.exe", L"dwm.exe", L"csrss.exe", L"wininit.exe", L"winlogon.exe",
  L"services.exe", L"lsass.exe", L"smss.exe", L"svchost.exe", L"sihost.exe",
  L"taskhostw.exe", L"ctfmon.exe", L"applicationframehost.exe",
  L"shellexperiencehost.exe", L"startmenuexperiencehost.exe",
  L"searchhost.exe", L"searchapp.exe", L"textinputhost.exe",
  L"systemsettings.exe", L"securityhealthsystray.exe", L"msmpeng.exe",
  L"conhost.exe", L"windowsterminal.exe", L"cmd.exe", L"powershell.exe",
  L"pwsh.exe", L"taskmgr.exe", L"drivexshare.exe", L"drivex.exe"
 };
 for (auto* p : protectedNames) if (_wcsicmp(exeBase, p) == 0) return true;
 if (keepLauncher && (_wcsicmp(exeBase, L"steam.exe") == 0 || _wcsicmp(exeBase, L"epicgameslauncher.exe") == 0)) return true;
 return false;
}

inline bool isKillableBgApp(const wchar_t* exeBase, bool keepLauncher) {
 static const wchar_t* apps[] = {
  L"chrome.exe", L"msedge.exe", L"brave.exe", L"firefox.exe", L"opera.exe",
  L"discord.exe", L"spotify.exe", L"code.exe", L"slack.exe", L"teams.exe",
  L"ms-teams.exe", L"onedrive.exe", L"telegram.exe", L"whatsapp.exe",
  L"vlc.exe", L"notepad.exe", L"obs64.exe", L"overwolf.exe",
  L"steamwebhelper.exe", L"battlenet.exe", L"eadesktop.exe",
  L"ubisoftconnect.exe", L"galaxyclient.exe", L"riotclientservices.exe",
  L"acrobat.exe", L"winword.exe", L"excel.exe", L"powerpnt.exe"
 };
 for (auto* a : apps) if (_wcsicmp(exeBase, a) == 0) return true;
 if (!keepLauncher && (_wcsicmp(exeBase, L"steam.exe") == 0 || _wcsicmp(exeBase, L"epicgameslauncher.exe") == 0)) return true;
 return false;
}

inline int boostRamForGame(HWND selfWin, bool keepLauncher = false) {
 stopGameMusic();
 struct BoostCtx {
  DWORD selfPid;
  HWND selfWin;
  bool keepLauncher;
  std::vector<HWND> toClose;
  std::vector<DWORD> pids;
 } ctx{ GetCurrentProcessId(), selfWin, keepLauncher, {}, {} };

 EnumWindows([](HWND h, LPARAM lp) -> BOOL {
  auto* c = reinterpret_cast<BoostCtx*>(lp);
  if (h == c->selfWin || !IsWindowVisible(h)) return TRUE;
  if (GetWindow(h, GW_OWNER) != nullptr) return TRUE;
  if (GetWindowLongW(h, GWL_EXSTYLE) & WS_EX_TOOLWINDOW) return TRUE;
  if (GetWindowTextLengthW(h) == 0) return TRUE;

  DWORD pid = 0;
  GetWindowThreadProcessId(h, &pid);
  if (!pid || pid == c->selfPid) return TRUE;

  HANDLE proc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
  if (!proc) return TRUE;
  wchar_t exePath[MAX_PATH]{};
  DWORD sz = MAX_PATH;
  bool ok = QueryFullProcessImageNameW(proc, 0, exePath, &sz) != FALSE;
  CloseHandle(proc);
  if (!ok) return TRUE;

  const wchar_t* base = PathFindFileNameW(exePath);
  if (isProtectedProcess(base, c->keepLauncher)) return TRUE;

  c->toClose.push_back(h);
  if (std::find(c->pids.begin(), c->pids.end(), pid) == c->pids.end())
   c->pids.push_back(pid);
  return TRUE;
 }, reinterpret_cast<LPARAM>(&ctx));

 for (HWND h : ctx.toClose) PostMessageW(h, WM_CLOSE, 0, 0);
 if (!ctx.toClose.empty()) Sleep(450);

 int closedCount = int(ctx.pids.size());
 HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
 if (snap != INVALID_HANDLE_VALUE) {
  PROCESSENTRY32W pe{ sizeof(pe) };
  if (Process32FirstW(snap, &pe)) {
   do {
    if (pe.th32ProcessID == ctx.selfPid || pe.th32ProcessID == 0) continue;
    if (isProtectedProcess(pe.szExeFile, keepLauncher)) continue;
    bool wasWindow = std::find(ctx.pids.begin(), ctx.pids.end(), pe.th32ProcessID) != ctx.pids.end();
    if (wasWindow || isKillableBgApp(pe.szExeFile, keepLauncher)) {
     HANDLE hp = OpenProcess(PROCESS_TERMINATE, FALSE, pe.th32ProcessID);
     if (hp) {
      if (TerminateProcess(hp, 0) && !wasWindow) ++closedCount;
      CloseHandle(hp);
     }
    }
   } while (Process32NextW(snap, &pe));
  }
  CloseHandle(snap);
 }

 SetProcessWorkingSetSize(GetCurrentProcess(), SIZE_T(-1), SIZE_T(-1));
 return closedCount;
}
