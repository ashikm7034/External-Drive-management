# DriveX

Small, portable Windows file manager for an external drive. Native C++17, Win32, GDI and Windows CNG. MIT licensed. Preview 0.2 for Windows 11 x64.

![Home sample](docs/home.png)

![This PC sample](docs/this-pc.png)

![Files view with fictional entries](docs/files.png)

## Quick start

Run the unsigned DriveX.exe as a normal user. No installer, browser runtime, background service or startup task is required. It opens G: if present as a local drive, otherwise C:. Check the volume label before modifying files. Click the address bar to pick a folder or another drive. Home shows six quick folders on the selected drive. Click a missing shortcut to confirm creation of an ordinary, unencrypted folder. This PC shows local fixed and removable drives and their available space. Click the active drive label to open its root.

- Double-click or press Enter to open an item. Right-click for actions. Ctrl+F filters names in the current folder. F5 refreshes. Backspace goes back.
- Use + or Ctrl+T to clone a tab and Ctrl+W to close it. Up to four depending on window width. Switching tabs resets navigation history.
- Select one item and use Ctrl+C, Ctrl+X and Ctrl+V within DriveX. Drop a single item from Windows Explorer to copy it. Windows handles progress. F2 opens a rename dialog for a new name in the same folder. Delete may permanently remove files, especially on external drives.
- Backups makes a manual full folder copy. Choose a separate physical disk. There is no incremental backup, backup verification or automatic schedule.
- Drive health shows capacity and file system with a shortcut to Windows properties. No SMART polling. Safe eject opens the Windows removal dialog. Confirm the correct device in Windows and wait for approval to unplug.
- F11 opens Game Station. Browse fictional titles with arrow keys or mouse. Esc returns. This demo never scans games, launches them, or maintains a game catalog.

![Game Station demo](docs/demo.png)

## Privacy and Vault limitations

No DriveX telemetry, remote artwork downloads, servers or saved browsing database. Windows shell operations, recent items, external apps, network folders and synced directories can expose data. DriveX does not block networking. Use local unsynced destinations for private data. Anyone with drive access can read ordinary folders. No app lock, full-volume encryption or game-folder protection.

Private Vault creates one encrypted copy per operation (1 byte through 64 MiB). Use a new neutral output name. Remember the original extension for restoration. Restore produces plaintext. The original remains readable. Choose a strong unique passphrase, store it safely, and test a restore under a new name. No password recovery. Keep independent backups. This preview has not had an independent security audit. Avoid relying on it for the only copy of sensitive data.

DXV1 stores the four-byte version, a 16-byte random salt, 12-byte random nonce, 16-byte authentication tag and ciphertext. Windows CNG provides PBKDF2-HMAC-SHA256 (600000 rounds, UTF-16LE password without terminator), AES-256-GCM and system randomness. The version is authenticated. Size and output filename remain visible. Operations allocate a file-sized buffer and can briefly block the UI. Vault never overwrites an existing output.

## Build and verify

Install Visual Studio Build Tools with Desktop development with C++ and a Windows SDK. Run from PowerShell at the project root.

~~~powershell
.\build.cmd
$p = Start-Process .\out\DriveX.exe -ArgumentList '--test' -Wait -PassThru
if ($p.ExitCode) { throw "Tests failed ($($p.ExitCode))" }
~~~

The build uses the static MSVC runtime. The test covers sorting, filtering, authenticated round trips, wrong passwords, modified ciphertext and a temporary file round trip. Run with --smoke in an interactive Windows session to exercise tabs and full screen. Use --preview from the project root to render synthetic screenshots into out/. Exit code zero means success.

## Contributing

Keep the app local by default. Use sample data in issues and screenshots. Never commit binaries, personal paths, disk reports, credentials or user data. Build and run the tests before submitting changes. Test file operations on disposable data. Long paths, accessibility, scaling and disconnected drives need further testing. File operations are single-selection. There is no persistent undo history.

