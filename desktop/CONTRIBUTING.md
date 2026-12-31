# Contributing

- Keep the Setup/Launcher dependency-free (Win32 + Windows system DLLs only).
- Changes from non-committers are reviewed by a maintainer before merging.
- Build scripts and CI configuration receive the same review attention as
  source code, because signed releases are built from them.
- Test both architectures (`./build.sh` produces x64 and x86) and describe
  what you verified on a real Windows machine in the pull request.
