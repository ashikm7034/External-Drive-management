# DriveX

Small, portable Windows file manager for an external drive. Native C++17, Win32, GDI and Windows CNG. MIT licensed. Preview 0.7 for Windows 11 x64.



![This PC sample](docs/this-pc.png)

![Files view with fictional entries](docs/files.png)

## Quick start

Run the unsigned DriveX-0.7.exe as a normal user. No installer, browser runtime, background service or startup task is required. It starts maximized on This PC. Only external USB storage volumes are listed. There is no fallback to internal drives. The label External HDD is highlighted. Check the drive letter before editing files. Click the address bar or press Ctrl+L, type a USB folder path and press Enter. Esc cancels. Right-click empty file space to create a folder, paste, refresh or sort. Click a missing shortcut to confirm creation of an ordinary, unencrypted folder. This PC shows USB drives and their available space. Click the active drive label to open its root.

- Use New or right-click blank space. Ctrl+N creates an empty file. Ctrl+Shift+N creates a folder. Enter a name first. Existing names are never overwritten. A file extension alone does not generate an Office document.
- Ctrl+click toggles an item. Shift+click or Shift+arrows selects a range. Ctrl+A selects all visible results. Ctrl+Shift+A clears them. Ctrl+I inverts. Home, End, PgUp and PgDn move the selection. Esc clears selection first.
- Multi-select supports copy, cut, paste, Copy to, Move to, Delete and drag-in. Ctrl+Shift+C explicitly copies full paths to the Windows clipboard after confirmation. Alt+Left, Right or Up navigates. Ctrl+Tab switches tabs.
- Double-click or press Enter to open an item. Right-click for actions. Ctrl+F filters names in the current folder. F5 refreshes. Backspace goes back.
- Use + or Ctrl+T to clone a tab and Ctrl+W to close it. Up to four depending on window width. Switching tabs resets navigation history.
- Select one or more items and use Ctrl+C, Ctrl+X and Ctrl+V within DriveX. Drop files from USB storage to copy them. Internal drive paths, network paths and linked folders are excluded. Windows handles progress. Folder navigation and file selection use built-in DriveX controls. Opening a regular file can launch its associated Windows app. F2 opens a rename dialog for a new name in the same folder. Delete may permanently remove files, especially on external drives.
- Backups makes a manual full folder copy. Choose a second external USB disk. There is no incremental backup, backup verification or automatic schedule.
- Drive health shows capacity and file system with a shortcut to Windows properties. No SMART polling. Safe eject opens the Windows removal dialog. Confirm the correct device in Windows and wait for approval to unplug.
- F11 opens Game Station. Browse fictional titles with arrow keys or mouse. Esc returns. This demo never scans games, launches them, or maintains a game catalog.

![Game Station demo](docs/demo.png)

## Phone sharing (experimental)

On a trusted private Wi-Fi network, open the external drive in DriveX. Choose Wi-Fi share, select your PC IPv4 address, and check individual files or enable Share full external drive. Full-drive mode offers read-only browsing of the entire selected USB volume, including ordinary personal photos and games. It excludes hidden, system, reparse points and .dxv files. Avoid sharing the entire drive with untrusted people. The default is off. Confirm your drive before starting.

For read-only full drive access, clear Allow uploads to DriveX Inbox before starting. Only enable Private network access if Windows asks. No router port forwarding or public firewall access is required. Windows and phone must be able to reach each other on the LAN over TCP 48173. Check network isolation and firewall if the phone cannot connect.

### Download manager

Open the portable app with --wifi to show the sharing panel immediately. The server remains off until Start sharing. Full external drive and uploads are preselected. Confirm full drive access only for trusted devices. In Downloads only mode, the rest of the drive stays private. After pairing, all paired users can read existing visible files directly inside DriveX Inbox\Downloads. Android can also add files there. Selected files mode does not support the manager. Full drive uploads from Android and paired browsers (including phones) go to DriveX Inbox. Select files in the browser to start uploading. The progress indicator shows the current file. Refresh after completion.

On Android, scan the QR, pair, paste a public direct HTTPS file link and choose Download to HDD. Keep the app in the foreground and on Wi-Fi. Android fetches the link and streams it to the PC. The source sees the phone network request. The PC receives the file and chosen name. Links requiring logins and ordinary web pages are unsupported. One link transfer runs at a time, without background execution or resume. Links without a size use a temporary app-cache file on the phone, limited to 512 MiB. Other files have the normal 64 GiB upload limit. Cancellation takes effect between chunks.

Use HDD downloads → Save & open to select a destination on the phone and open the saved copy in a compatible viewer. This leaves a copy at your chosen location. A failed save can leave a partial file there. Do not open untrusted content.

### Photo previews and transfers

Windows shows thumbnails in the list and a larger preview in Details. On Android choose Browse external HDD after pairing. Tap a file to save and open a phone copy. The paired web view also shows thumbnails in full drive and downloads modes. JPG, PNG, GIF and BMP previews are limited to 64 MiB and 50 megapixels per source. Unsupported files use icons. DriveX keeps its thumbnail caches in memory.

Android sends up to two individually selected files at once. Folder uploads are sequential. Speed depends on Wi-Fi, phone and disk performance. Cancel stops remaining work and leaves completed files in place.

### Android 8 or later

Install the locally signed DriveX-Android-0.7.apk. Scan the Windows QR in the app. The code contains the local URL and certificate SHA-256 fingerprint. The Android app checks this fingerprint before transmitting the OTP. Enter the six-digit code and tap Pair. Pick files or choose an Android folder and confirm Send to HDD. Keep the app open. The Android share sheet also accepts one or multiple content URIs and plain text. Source apps must grant read access and provide a file size. Android limits which directories can be selected. Folder transfer is a one-time recursive upload, not a live phone server. Empty folders are skipped. Transfers save under DriveX Inbox and retain subfolders. Duplicate names receive a numeric suffix. Uploads are limited to 64 GiB per file, free disk space and filesystem restrictions. Failure can leave a partial batch. Do not run untrusted uploads.

### Browser access

Scan with the phone camera or enter the shown HTTPS address. For a self-signed certificate check the SHA-256 fingerprint displayed in DriveX before entering a code. If the browser cannot show the certificate or refuses the connection, do not proceed. Never install a root certificate or disable browser security. Browser access is read-only.

Each OTP expires after three minutes or five failures. Sessions last 15 minutes, or up to eight hours with Trust enabled. Closing the sharing window or stopping the server expires all sessions. Android also forgets the session when its process ends. Use New code to pair another device, Revoke all to reset access. Downloaded copies remain. The .NET Framework 4.8 helper is embedded in the EXE and only runs while its window is open. The helper uses the user temp directory. This is an experimental tool, not a security boundary. Windows files, app binaries and test data can reside on internal storage.

## Privacy and Vault limitations

No DriveX telemetry, remote artwork downloads, servers or saved browsing database. Windows shell operations, recent items, external apps, network folders and synced directories can expose data. Sharing is off by default. DriveX does not block networking. Use local unsynced destinations for private data. Anyone with drive access can read ordinary folders. No app lock, full-volume encryption or game-folder protection.

Private Vault creates one encrypted copy per operation (1 byte through 64 MiB). Use a new neutral output name. Remember the original extension for restoration. Restore produces plaintext. The original remains readable. Choose a strong unique passphrase, store it safely, and test a restore under a new name. No password recovery. Keep independent backups. This preview has not had an independent security audit. Avoid relying on it for the only copy of sensitive data.

DXV1 stores the four-byte version, a 16-byte random salt, 12-byte random nonce, 16-byte authentication tag and ciphertext. Windows CNG provides PBKDF2-HMAC-SHA256 (600000 rounds, UTF-16LE password without terminator), AES-256-GCM and system randomness. The version is authenticated. Size and output filename remain visible. Operations allocate a file-sized buffer and can briefly block the UI. Vault never overwrites an existing output.

## Build and verify

Install Visual Studio Build Tools with Desktop development with C++ and a Windows SDK. Run from PowerShell at the project root. Run .\dependencies.ps1 before build.cmd to restore QRCoder. For Android run .\dependencies.ps1 -Android and .\android\build.ps1 with Android SDK 36, Build Tools 36.0.0 and JDK 21. The local signing files under out/apk are private. Back them up outside Git. QRCoder and ZXing license texts are in licenses/. Run out\DriveXShare.exe --test for synthetic loopback HTTPS tests.

~~~powershell
.\build.cmd
$p = Start-Process .\out\DriveX-0.7.exe -ArgumentList '--test' -Wait -PassThru
if ($p.ExitCode) { throw "Tests failed ($($p.ExitCode))" }
~~~

The build uses the static MSVC runtime. The test covers sorting, filtering, authenticated round trips, wrong passwords, modified ciphertext and a temporary file round trip. Run with --smoke in an interactive Windows session to exercise tabs and full screen. Use --preview from the project root to render synthetic screenshots into out/. Exit code zero means success.

## Contributing

Keep the app local by default. Use sample data in issues and screenshots. Never commit binaries, personal paths, disk reports, credentials or user data. Build and run the tests before submitting changes. Test file operations on disposable data. Long paths, accessibility, scaling and disconnected drives need further testing. Open and rename work on one item at a time. There is no persistent undo history.
