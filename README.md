# DriveX

Small, portable Windows file manager for an external drive. Native C++17, Win32, GDI and Windows CNG. MIT licensed. Preview 0.4 for Windows 11 x64.



![This PC sample](docs/this-pc.png)

![Files view with fictional entries](docs/files.png)

## Quick start

Run the unsigned DriveX-0.4.exe as a normal user. No installer, browser runtime, background service or startup task is required. It starts maximized on This PC. The label External HDD is highlighted. Check the drive letter before editing files. Click the address bar or press Ctrl+L, type a local folder path and press Enter. Esc cancels. Right-click empty file space to create a folder, paste, refresh or sort. Click a missing shortcut to confirm creation of an ordinary, unencrypted folder. This PC shows local fixed and removable drives and their available space. Click the active drive label to open its root.

- Use New or right-click blank space. Ctrl+N creates an empty file. Ctrl+Shift+N creates a folder. Enter a name first. Existing names are never overwritten. A file extension alone does not generate an Office document.
- Ctrl+click toggles an item. Shift+click or Shift+arrows selects a range. Ctrl+A selects all visible results. Ctrl+Shift+A clears them. Ctrl+I inverts. Home, End, PgUp and PgDn move the selection. Esc clears selection first.
- Multi-select supports copy, cut, paste, Copy to, Move to, Delete and drag-in. Ctrl+Shift+C explicitly copies full paths to the Windows clipboard after confirmation. Alt+Left, Right or Up navigates. Ctrl+Tab switches tabs.
- Double-click or press Enter to open an item. Right-click for actions. Ctrl+F filters names in the current folder. F5 refreshes. Backspace goes back.
- Use + or Ctrl+T to clone a tab and Ctrl+W to close it. Up to four depending on window width. Switching tabs resets navigation history.
- Select one or more items and use Ctrl+C, Ctrl+X and Ctrl+V within DriveX. Drop multiple files or folders from Windows to copy them. Windows handles progress. Folder navigation and file selection use built-in DriveX controls. Opening a regular file can launch its associated Windows app. F2 opens a rename dialog for a new name in the same folder. Delete may permanently remove files, especially on external drives.
- Backups makes a manual full folder copy. Choose a separate physical disk. There is no incremental backup, backup verification or automatic schedule.
- Drive health shows capacity and file system with a shortcut to Windows properties. No SMART polling. Safe eject opens the Windows removal dialog. Confirm the correct device in Windows and wait for approval to unplug.
- F11 opens Game Station. Browse fictional titles with arrow keys or mouse. Esc returns. This demo never scans games, launches them, or maintains a game catalog.

![Game Station demo](docs/demo.png)

## Phone sharing (experimental)

Open a folder in DriveX, then choose Wi-Fi share. Select the PC address for your private network and check individual files. Press Start sharing only on a network you trust. Allow private networks only if prompted by Windows Firewall. No port forwarding. Open the displayed HTTPS URL from Android Chrome or iPhone Safari on that Wi-Fi.

The server uses a temporary self-signed certificate. Browser warnings are expected. Compare its SHA-256 fingerprint with DriveX before proceeding. If you cannot inspect it or the browser refuses the connection, stop. Never install a root certificate or disable browser security. Physical phone compatibility has not been verified.

Enter the six-digit code once within three minutes. Five failed tries invalidate it. New code pairs another browser. Sessions last 15 minutes, or up to eight hours with Trust checked. Trust is a secure browser cookie and ends when sharing stops. Revoke all disconnects clients and clears codes. Access covers all checked files, read-only. Existing downloads stay on phones. No folder trees, encrypted .dxv files, uploads or remote game catalog.

The optional .NET Framework 4.8 helper is embedded in the EXE and runs only while its window is open. It binds the selected private IPv4 address on TCP port 48173 only after Start. It holds selected files open read-only. Stop sharing before editing those files or ejecting. Do not share sensitive material with this experimental feature. Run out\DriveXShare.exe --test for the loopback HTTPS integration test.

## Privacy and Vault limitations

No DriveX telemetry, remote artwork downloads, servers or saved browsing database. Windows shell operations, recent items, external apps, network folders and synced directories can expose data. Sharing is off by default. DriveX does not block networking. Use local unsynced destinations for private data. Anyone with drive access can read ordinary folders. No app lock, full-volume encryption or game-folder protection.

Private Vault creates one encrypted copy per operation (1 byte through 64 MiB). Use a new neutral output name. Remember the original extension for restoration. Restore produces plaintext. The original remains readable. Choose a strong unique passphrase, store it safely, and test a restore under a new name. No password recovery. Keep independent backups. This preview has not had an independent security audit. Avoid relying on it for the only copy of sensitive data.

DXV1 stores the four-byte version, a 16-byte random salt, 12-byte random nonce, 16-byte authentication tag and ciphertext. Windows CNG provides PBKDF2-HMAC-SHA256 (600000 rounds, UTF-16LE password without terminator), AES-256-GCM and system randomness. The version is authenticated. Size and output filename remain visible. Operations allocate a file-sized buffer and can briefly block the UI. Vault never overwrites an existing output.

## Build and verify

Install Visual Studio Build Tools with Desktop development with C++ and a Windows SDK. Run from PowerShell at the project root.

~~~powershell
.\build.cmd
$p = Start-Process .\out\DriveX-0.4.exe -ArgumentList '--test' -Wait -PassThru
if ($p.ExitCode) { throw "Tests failed ($($p.ExitCode))" }
~~~

The build uses the static MSVC runtime. The test covers sorting, filtering, authenticated round trips, wrong passwords, modified ciphertext and a temporary file round trip. Run with --smoke in an interactive Windows session to exercise tabs and full screen. Use --preview from the project root to render synthetic screenshots into out/. Exit code zero means success.

## Contributing

Keep the app local by default. Use sample data in issues and screenshots. Never commit binaries, personal paths, disk reports, credentials or user data. Build and run the tests before submitting changes. Test file operations on disposable data. Long paths, accessibility, scaling and disconnected drives need further testing. Open and rename work on one item at a time. There is no persistent undo history.



