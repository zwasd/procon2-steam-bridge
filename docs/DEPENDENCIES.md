# ProCon2 Steam Bridge — Dependencies

CMake downloads these at the first build and verifies their SHA-256 hashes. See
[SECURITY.md](SECURITY.md) for the rules.

| | Opus | GoogleTest |
|---|---|---|
| Version | 1.6.1 | 1.18.0 |
| Purpose | Compresses sound for the headphone jack | Unit tests only; not in the programs |
| License | BSD 3-Clause, with royalty-free patent licences | BSD 3-Clause |
| Maintainer | Xiph.Org Foundation | Google |
| Source | <https://github.com/xiph/opus> | <https://github.com/google/googletest> |
| Pinned in | `cmake/Opus.cmake` | `cmake/GoogleTest.cmake` |

Opus, checked on 2026-12-26: 1.6.1 was the newest release, and its GitHub page listed no security advisories. That is
not an audit. We only compress our own PC's sound with it, and never decode data from outside.

Every release must include `LICENSE` and `THIRD_PARTY_NOTICES.txt`, which holds the licence texts of Opus,
SDL and Pad2Link. When Opus is updated, copy its text again from `COPYING` in its source.

A few small parts of our code are adapted from SDL and Pad2Link. `THIRD_PARTY_NOTICES.txt` lists them, and a comment
marks each one. Add any new ones there too.

`usbip-win2` is not part of the build. The user installs it separately; see [SECURITY.md](SECURITY.md).

`tools\package.ps1` downloads the Inno Setup 7.1.1 compiler from the NuGet package `Tools.InnoSetup`, and verifies its
SHA-256 hash. The package is unofficial, but its compiler has a valid signature from Pyrsys B.V. (checked on 2026-12-27).
It allows free use, also commercially. Its setup and uninstall program becomes part of our installer, not of our program.
