# Adventure of Liberty — Setup & Launcher (Windows)

Open-source Windows Setup and Launcher for
[Adventure of Liberty](https://www.adventureofliberty.com), written in native
Win32 C++ with no third-party runtime dependencies (Windows system DLLs only).
Builds are produced for both 64-bit and 32-bit Windows.

This directory contains only the Setup/Launcher. The game itself is not in
this repository: the programs download the game files listed by the public
manifest, verify every file with SHA-256, and update only the files that
changed.

## What it does

### AOL-Setup.exe
Step-by-step installer: welcome → terms/privacy (institutional documents of
the official site as individual clickable links; only the Terms + Privacy
acceptance is required, news/usage-data choices are optional) → install
folder, optional desktop shortcut and "open the launcher when the installer
closes" → installation with progress → **Concluir** (Finish) with a thank-you
message. It installs the game from the manifest and extracts the embedded
Launcher (same architecture) into the chosen folder.

### AOL-Launcher.exe
- Official artwork skin, resizable window; painted buttons are clickable:
  Site / Loja (Shop) / Suporte (Support), Verificar Arquivos (Verify Files),
  Configurações (Settings) and a large JOGAR (Play) button.
- Latest news as clickable titles only, fetched in real time from
  `https://launcher.adventureofliberty.com/api/news`; clicking opens the news
  post on the official site.
- Server status dot: green = Online, yellow = Manutenção (Maintenance),
  red = Offline; hovering reveals the status name. Play is enabled only when
  the server is Online, the installed version is current, and verification
  has passed.
- **Atualizar (Update)** appears when a new version is published and downloads
  only changed files (size + SHA-256 comparison against
  `https://launcher.adventureofliberty.com/api/manifest`), in parts, with
  progress and cancellation. After updating it verifies everything once.
- **Verificar (Verify)** checks the hash of every installed file; on
  divergence it asks before updating only what changed.
- Fast local cache (`.aol-cache.txt` in the game folder plus a copy in
  `%TEMP%`) so unchanged files are not re-read on every start.
- Manifest, news and server status are re-checked every 30 seconds.

## Uninstalling

Close the game and the Launcher, delete the installation folder chosen in
Setup, and delete the optional "Adventure of Liberty" desktop shortcut. The
Setup does not install services or drivers and does not require administrator
rights (`asInvoker`).

## Privacy

The Setup and Launcher contact only `launcher.adventureofliberty.com`
(manifest, news titles, server status and the game files listed in the
manifest) and open official-site pages in the browser when the user clicks a
link. They do not collect or send personal data. Optional news/usage-data
choices in Setup are unchecked by default. See the official
[Privacy Policy](https://www.adventureofliberty.com/privacidade).

## Building

Requirements: [Zig](https://ziglang.org) 0.13.0 (used as the C++ cross
compiler and resource compiler).

```sh
cd desktop
ZIG=/path/to/zig ./build.sh
```

Outputs in `desktop/dist/`: `AOL-Setup.exe`, `AOL-Setup-x64.exe`,
`AOL-Setup-x86.exe`, `AOL-Launcher.exe`, `AOL-Launcher-x64.exe`,
`AOL-Launcher-x86.exe` and `SHA256SUMS.txt`. The same build runs in GitHub
Actions (`.github/workflows/desktop-build.yml`) on GitHub-hosted runners.

## Code signing policy

Free code signing provided by [SignPath.io](https://about.signpath.io),
certificate by [SignPath Foundation](https://signpath.org).

Only binaries built by this repository's GitHub Actions workflow from tagged
releases are submitted for signing; locally built binaries are never signed.
Every signing request requires manual approval by a project approver. See
[CODE_SIGNING_POLICY.md](CODE_SIGNING_POLICY.md).

## License

Source code: [MIT](LICENSE). Trademarks and brand artwork: see
[NOTICE.md](NOTICE.md).
