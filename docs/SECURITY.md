# ProCon2 Steam Bridge — Security

To report a problem, use "Report a vulnerability" under Security on GitHub if it is offered. Otherwise open an issue
that asks for a private contact, without details.

## Known risks

### The programs are not signed

Windows cannot say who made them, and will probably warn. `SHA256SUMS.txt` shows whether a download is damaged, but not
who made it, because anyone who could replace the files could replace that one too.

### usbip-win2

It can crash Windows, and any program on the PC can use it. See the review in [STEAM_TEST_PLAN.md](STEAM_TEST_PLAN.md).

### Bluetooth pairing risks

Assessed on 2026-12-26 from our code and published research. Pairing has not been tried on a controller.

Already true without pairing:
- The link is not encrypted. Someone nearby with the right equipment can record buttons and motion.
- Addresses can be faked. While the program waits for a controller, someone nearby could pose as the chosen one
  and send input. It reaches Windows only as a gamepad, but Steam's desktop layout can turn that into mouse
  and keyboard input. Close the program when not playing, and consider turning that layout off.

Added by pairing:
- The controller forgets its console until it is paired there again.
- When it reconnects, it broadcasts this PC's Bluetooth address, which could help someone recognise the PC.
- The key can be recorded. Half of it appears to be the same in every controller, and the other half is sent
  unencrypted. So pairing does not prove that a controller is genuine. We neither use nor keep the key.

Rules:
- Never read a stored pairing key over Bluetooth. A console may still use it.
- Never pair without `--replace-console` or an equally clear request from the user.
- Do not write keys to the Windows Bluetooth registry to encrypt the link. That needs administrator rights and
  undocumented settings, and the key could still have been recorded during pairing.

### Saved controllers

`%LOCALAPPDATA%\ProCon2SteamBridge\controllers.txt` lists the controllers used before: a number and the full Bluetooth
address of each, its headphone sound and volume, and its name if the user chose one. Control characters are removed from
names, because Windows shows them in menus and notifications. It holds no keys. Being on the list gives a controller no
extra access, because the user still picks it each time. `volume.txt` next to it holds the volume that earlier versions
used for all controllers. If it is damaged, the quiet default is used. If `controllers.txt` cannot be read, it is
not replaced. The uninstaller asks before it deletes them, and removes the value `ProCon2SteamBridge` in
`HKCU\Software\Microsoft\Windows\CurrentVersion\Run`, which exists while Start with Windows is on.

### The local USB/IP port

Each virtual controller listens on `127.0.0.1` only, so other computers cannot reach it. But any program on this PC,
also from another Windows account, can connect before `usbip-win2` does. It could then read the controller's input, make
it vibrate, or keep it out of Steam. It cannot run code, reach files, or change the controller's memory or pairing.
We do not check who connects. Not yet known: whether Windows names a reliable owner for the connection that
`usbip-win2` makes. That needs a test while it is attached.

### Where DLLs come from

The programs load the DLLs they are linked to only from System32 (`/DEPENDENTLOADFLAG:0x800`), not from their own folder,
where someone could have placed a harmful one. The Visual C++ runtime is built in, so no other DLLs are needed. Builds
with AddressSanitizer leave this out, because its DLL is not in System32.

## Rules

Programs:
- No administrator rights. Only the installer asks for them, to write to Program Files.
- Bounds-check all data from Bluetooth, USB, files and other programs, and fuzz every parser of it.
- Never log keys. Do not log Bluetooth addresses in full unless the user asks.

Installer:
- It installs only our program. It says if `usbip-win2` is missing, but never installs it.
- It changes no Windows security settings.
- The uninstaller removes the program and its `Run` value. It deletes saved controllers only if the user agrees.
  Both apply to the account that approves the removal; other accounts keep theirs.

Dependencies:
- Pin the version and hash of each one, and list it in [DEPENDENCIES.md](DEPENDENCIES.md). Remove unused ones.
- Check for security problems before each release. Because the Visual C++ runtime is built in, its fixes also need
  a new release.

Releases have a version, the commit, checksums, an SBOM, the licences, known limits, and steps to install and remove.

Signing:
- Never commit private keys, or show them to Claude Code or in build logs. Prefer keys kept in hardware.
- Add a timestamp to signatures.

A driver of our own, if there ever is one:
- Only released with Microsoft's production signature, after HLK tests where they apply. An EV certificate alone may not
  be enough; check the current requirements first. Test signing stays on test machines.
- Follow the documented WDK rules. Check every request: type, size, buffers and device state.
- Handle cancelling, removal and power changes, and run Driver Verifier.
- Only our own program may use it, and it does not interpret controller data in the kernel.

Never ask users to turn off Secure Boot, Memory Integrity, driver signature enforcement or their antivirus, or to install
certificates. If a feature needs that, leave it out and say so.
