#pragma once

struct GameEntry {
 S name, exe, dir;
 bool demo = false, addCard = false;
 COLORREF color = RGB(126, 179, 237);
};

inline std::vector<GameEntry> gameList;
inline bool gameBoost = true;
inline S gameNotice;

inline S gamesConfigPath() {
 wchar_t local[MAX_PATH]{};
 if (!SHGetSpecialFolderPathW(nullptr, local, CSIDL_LOCAL_APPDATA, TRUE)) return {};
 S d = join(local, L"DriveX");
 CreateDirectoryW(d.c_str(), nullptr);
 return join(d, L"games.txt");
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

inline void addDetectedGame(const S& exePath, const S& customName = L"") {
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
 if (!isUri) {
  wchar_t dirBuf[MAX_PATH]{};
  lstrcpynW(dirBuf, exePath.c_str(), MAX_PATH);
  PathRemoveFileSpecW(dirBuf);
  e.dir = dirBuf;
 }
 e.name = display;
 e.color = palette[gameList.size() % 5];
 gameList.push_back(std::move(e));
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
     bool match = StrStrIW(fn.c_str(), n.c_str()) != nullptr;
     if ((match && !matchedFolder) || (match == matchedFolder && sz > bestSize)) {
      bestExe = join(fullPath, fn);
      bestSize = sz;
      matchedFolder = match;
     }
    } while (FindNextFileW(gh, &gd));
    FindClose(gh);
   }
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
  if (appid.empty() || name.empty() || appid == L"228980") continue;
  addDetectedGame(L"steam://rungameid/" + appid, name);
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
 gameList.clear();
 // 1. Manually added games
 S cfg = gamesConfigPath();
 if (!cfg.empty()) {
  std::wifstream in(cfg);
  S line;
  while (std::getline(in, line)) {
   if (!line.empty() && line.back() == L'\r') line.pop_back();
   if (!line.empty()) addDetectedGame(line);
  }
 }
 // 2. External & local Games / Steam / Epic folders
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
 // 3. Desktop game shortcuts (.url from Steam/Epic/etc.)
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

inline bool isProtectedProcess(const wchar_t* exeBase, bool keepSteam) {
 static const wchar_t* protectedNames[] = {
  L"explorer.exe", L"dwm.exe", L"csrss.exe", L"wininit.exe", L"winlogon.exe",
  L"services.exe", L"lsass.exe", L"smss.exe", L"svchost.exe", L"sihost.exe",
  L"taskhostw.exe", L"ctfmon.exe", L"applicationframehost.exe",
  L"shellexperiencehost.exe", L"startmenuexperiencehost.exe",
  L"searchhost.exe", L"searchapp.exe", L"textinputhost.exe",
  L"systemsettings.exe", L"securityhealthsystray.exe", L"msmpeng.exe",
  L"conhost.exe", L"windowsterminal.exe", L"cmd.exe", L"powershell.exe",
  L"pwsh.exe", L"taskmgr.exe", L"drivexshare.exe"
 };
 for (auto* p : protectedNames) if (_wcsicmp(exeBase, p) == 0) return true;
 if (keepSteam && (_wcsicmp(exeBase, L"steam.exe") == 0 || _wcsicmp(exeBase, L"epicgameslauncher.exe") == 0)) return true;
 return false;
}

inline int boostRamForGame(HWND selfWin, bool keepLauncher = false) {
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
 if (!ctx.toClose.empty()) Sleep(350);

 SetProcessWorkingSetSize(GetCurrentProcess(), SIZE_T(-1), SIZE_T(-1));
 return int(ctx.pids.size());
}
