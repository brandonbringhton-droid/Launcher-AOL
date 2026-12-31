# SignPath Foundation — application draft (Adventure of Liberty Setup & Launcher)

Submit at https://signpath.org/apply.html as the repository owner, with MFA
enabled on GitHub and SignPath. Do not submit until the checklist at the end
is fully true.

## Answers

- **Project name:** Adventure of Liberty Setup & Launcher
- **Project description:** Open-source Windows Setup and Launcher for the
  Adventure of Liberty game. Native Win32 C++, no third-party runtime
  dependencies. It downloads the game files listed by a public manifest,
  verifies SHA-256 hashes, updates only changed files, shows clickable news
  titles and the server status, and launches the game. The game itself is
  not part of this repository or of the signed binaries.
- **Repository URL:** https://github.com/brandonbringhton-droid/Launcher-AOL
  (desktop source in `desktop/`)
- **License:** MIT (OSI-approved), see `desktop/LICENSE`. No commercial
  dual-licensing. Trademark/brand notice in `desktop/NOTICE.md`.
- **Programming language / build:** C++17 (Win32), cross-compiled with the
  pinned Zig 0.13.0 toolchain in GitHub Actions on GitHub-hosted runners
  (`.github/workflows/desktop-build.yml`); the Zig download is
  checksum-verified in the workflow.
- **Download / release URL:**
  https://github.com/brandonbringhton-droid/Launcher-AOL/releases
  (also linked from https://www.adventureofliberty.com)
- **Artifacts to sign:** `AOL-Setup.exe`, `AOL-Setup-x64.exe`,
  `AOL-Setup-x86.exe`, `AOL-Launcher.exe`, `AOL-Launcher-x64.exe`,
  `AOL-Launcher-x86.exe` — all built by the workflow above and uploaded as a
  GitHub Actions artifact before submission. The Setup embeds the Launcher
  built in the same workflow run (same architecture).
- **Code signing policy:** `desktop/CODE_SIGNING_POLICY.md`, linked from
  `desktop/README.md` and the repository home page, including the required
  attribution: "Free code signing provided by SignPath.io, certificate by
  SignPath Foundation".
- **Team roles:** Authors/reviewers = repository maintainers; approver =
  repository owner, approving each signing request manually. MFA enabled on
  GitHub and SignPath for all team members.
- **Privacy:** no personal data collected or sent; runtime contact only with
  `launcher.adventureofliberty.com` (manifest, news titles, server status,
  game files) and official-site pages opened on user click. Policy:
  https://www.adventureofliberty.com/privacidade
- **Uninstallation:** delete the installation folder and the optional desktop
  shortcut; no services, drivers or administrator rights involved.

## Artifact configuration (create in SignPath after approval)

Root element `zip-file` (GitHub Actions artifacts are ZIP archives) signing
every `.exe` in the artifact, with file metadata restrictions enforcing:
product name `Adventure of Liberty`, identical product version across all
binaries in a build. Suggested slugs: project `adventure-of-liberty`,
signing policy `release-signing`, artifact configuration `windows-exe`.

Then set in GitHub (Settings → Secrets and variables → Actions):
secret `SIGNPATH_API_TOKEN`; variables `SIGNPATH_ORGANIZATION_ID`,
`SIGNPATH_PROJECT_SLUG`, `SIGNPATH_SIGNING_POLICY_SLUG`,
`SIGNPATH_ARTIFACT_CONFIGURATION_SLUG`. The workflow's `sign` job stays
skipped until the variables exist.

## Pre-submission checklist

- [ ] Desktop source, artwork assets and CI are all in the public repository
      and the workflow build is green on `main`.
- [ ] A first release (`desktop-v1.0.0`) is published on GitHub Releases with
      the unsigned executables and `SHA256SUMS.txt`, in the exact form to be
      signed, and the download page documents the functionality.
- [ ] Code signing policy is linked from the repository home page and the
      release/download page.
- [ ] MFA is enabled for every team member on GitHub and SignPath.
- [ ] The artwork/trademark position in `desktop/NOTICE.md` is accepted as
      final (if SignPath requires every embedded asset under an OSI license,
      the owner must decide on licensing the artwork before applying).
