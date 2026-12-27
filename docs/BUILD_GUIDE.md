# ProCon2 Steam Bridge — Build Guide

## What you need

- Windows 11 x64
- Visual Studio 2026 with "Desktop development with C++": MSVC 14.52 or later, a Windows 11 SDK, and CMake 4.5 or later
- Git

Known to work on 2026-12-25: Visual Studio 18.13, MSVC 14.52, Windows SDK 28000, CMake 4.5. The Windows Driver Kit is not
needed.

## Build and check

From any PowerShell window, in the folder of the repository:

```powershell
.\tools\check.ps1                 # Everything, in parallel
.\tools\check.ps1 -Step release   # Only the release build and its tests
```

The programs are then in `build\release\bin`. [CODING_STANDARDS.md](CODING_STANDARDS.md) says what each check does.
The first build downloads GoogleTest and Opus, and verifies their SHA-256 hashes.

To run CMake yourself, open "x64 Native Tools Command Prompt for VS 2026"; the ordinary Developer PowerShell targets
x86. `cmake --preset vs2026` creates a Visual Studio solution in `build\vs2026`.

For VS Code, run `.\tools\check.ps1 -Step debug` once. The error checking in the editor uses the settings that the
debug build writes, so run it again after adding files.

## Release

1. Change the version in `CMakeLists.txt`. Update the README and the roadmap.
2. Run `.\tools\check.ps1`, and commit.
3. Run `.\tools\package.ps1`. It writes the installer, the zip file, the SBOM and `SHA256SUMS.txt` to `build\packages`.
   It downloads the Inno Setup compiler, verifies its hash and only unpacks it.
4. Install, start, and remove the installed version. Start the one from the zip file. Try both with a real controller.
5. Tag the commit `v` and the version, push it, and create a release on GitHub with all files in `build\packages`
   except the folder. State the known limits, and that the files are not signed.
