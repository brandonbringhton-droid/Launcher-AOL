# Code signing policy

Free code signing provided by [SignPath.io](https://about.signpath.io),
certificate by [SignPath Foundation](https://signpath.org).

## What is signed

Only the Windows executables built from this repository's source code by the
GitHub Actions workflow `.github/workflows/desktop-build.yml` on
GitHub-hosted runners, from tagged releases:

- `AOL-Setup.exe`, `AOL-Setup-x64.exe`, `AOL-Setup-x86.exe`
- `AOL-Launcher.exe`, `AOL-Launcher-x64.exe`, `AOL-Launcher-x86.exe`

Locally built binaries are never submitted for signing. The game files that
the Setup/Launcher download at runtime are not part of this repository and
are not signed with this project's certificate; their integrity is verified
by the SHA-256 hashes in the public manifest.

## Team roles

- Authors / committers and reviewers: the repository maintainers
  (`brandonbringhton-droid` and collaborators with write access). Every
  change proposed by a non-committer is reviewed by a maintainer before
  merging.
- Approvers: the repository owner approves each signing request manually in
  SignPath before a release is signed.

All team members use multi-factor authentication on GitHub and SignPath.

## Privacy policy

This program will not transfer any information to other networked systems
unless specifically requested by the user or the person installing or
operating it. At runtime it contacts only
`launcher.adventureofliberty.com` (public manifest, news titles, server
status and the game files listed in the manifest) and opens official-site
pages in the browser when the user clicks a link. Full policy:
https://www.adventureofliberty.com/privacidade
