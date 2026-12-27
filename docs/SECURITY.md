
# ProCon2 Steam Bridge — Security Policy

## 1. Security objectives

Security is a primary product requirement.

The project must:
- Protect Windows kernel integrity.
- Minimize privileged code.
- Avoid unnecessary third-party drivers.
- Validate external input.
- Protect signing credentials.
- Provide trustworthy installation and updates.
- Support responsible vulnerability disclosure.

## 2. Privilege separation

### Standard user mode

These components should run without administrator privileges where possible:

- Bluetooth service
- Protocol engine
- Controller core
- GUI
- Diagnostics
- Logging

### Elevated operations

Administrator privileges may be required for:
- Driver installation
- Driver removal
- Driver package registration
- Certain device configuration operations

Do not run the complete GUI permanently as administrator.

## 3. Kernel driver requirements

The driver must:
- Use documented WDK APIs.
- Minimize attack surface.
- Validate every IOCTL.
- Validate buffer sizes.
- Validate request types.
- Validate device state.
- Handle cancellation correctly.
- Handle concurrent requests safely.
- Handle device removal safely.
- Handle power transitions.
- Avoid unsafe pointer operations.
- Avoid arbitrary memory access.
- Avoid unnecessary kernel dependencies.

Never trust Bluetooth data without validation.

## 4. Bluetooth and protocol security

Treat received Bluetooth data as untrusted.

Requirements:
- Bounds-check every report.
- Validate report lengths.
- Reject malformed packets.
- Handle unexpected report identifiers.
- Avoid integer overflow.
- Avoid out-of-bounds access.
- Handle disconnects during processing.
- Test malformed and truncated reports.
- Fuzz every parser of untrusted data.
- Use safe memory ownership.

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
not replaced. An uninstaller must remove this folder, and the value `ProCon2SteamBridge` in
`HKCU\Software\Microsoft\Windows\CurrentVersion\Run`, which exists while Start with Windows is on.

### The local USB/IP port

Each virtual controller listens on `127.0.0.1` only, so other computers cannot reach it. But any program on this PC,
also from another Windows account, can connect before `usbip-win2` does. It could then read the controller's input, make
it vibrate, or keep it out of Steam. It cannot run code, reach files, or change the controller's memory or pairing.
We do not check who connects. Not yet known: whether Windows names a reliable owner for the connection that
`usbip-win2` makes. That needs a test while it is attached.

### Where DLLs come from

The programs load the DLLs they are linked to only from System32 (`/DEPENDENTLOADFLAG:0x800`), not from their own folder,
where someone could have placed a harmful one. So a release needs the Visual C++ runtime installed; a copy next to the
program is ignored. Builds with AddressSanitizer leave this out, because its DLL is not in System32.

## 5. IPC and IOCTL security

- Restrict device access.
- Validate message lengths.
- Validate message versions.
- Validate message types.
- Reject unknown operations.
- Prevent arbitrary device configuration.
- Avoid unnecessary functionality.
- Document every IOCTL.

Never create an unrestricted privileged command interface.

## 6. Driver signing

Production drivers must use Microsoft's supported signing process.

Requirements:
- No test-signed production releases.
- No unsigned public drivers.
- No disabling signature enforcement.
- No disabling Secure Boot.
- Microsoft dashboard signing.
- Prefer HLK-tested production signing.
- Protect private signing keys.
- Timestamp release signatures.

Development signing must be isolated from production.

## 7. Certificate security

Never:
- Commit signing certificates with private keys.
- Include private keys in GitHub repositories.
- Distribute development signing credentials.
- Automatically trust unexplained certificates.
- Modify trusted certificate stores without documented justification.

Use hardware-backed key protection where practical.

## 8. Dependencies

Every dependency must have:
- Name
- Version
- License
- Source repository
- Security status
- Purpose
- Maintainer information

Requirements:
- Pin versions.
- Review updates.
- Remove unused dependencies.
- Audit third-party code.
- Generate an SBOM.
- Track known vulnerabilities.

## 9. Application security

- Avoid unnecessary administrator privileges.
- Validate configuration files.
- Protect update mechanisms.
- Verify signed updates.
- Avoid executing downloaded scripts automatically.
- Avoid storing sensitive information.
- Keep logs free of credentials.
- Restrict local IPC.
- Handle unexpected termination safely.

## 10. Installation security

The installer must:
- Explain privileged operations.
- Verify driver package integrity.
- Install only required components.
- Preserve Windows security settings.
- Provide clear errors.
- Support clean removal.
- Avoid silently installing unrelated software.

## 11. Release security

Every public release should include:
- Version number.
- Source revision.
- Build instructions.
- Signed binaries where applicable.
- SHA-256 checksums.
- SBOM.
- License information.
- Security notes.
- Known limitations.
- Installation instructions.
- Uninstallation instructions.

## 12. Vulnerability reporting

Create a private GitHub vulnerability reporting process.

Maintain:
- Security contact.
- Vulnerability acknowledgement process.
- Remediation process.
- Coordinated disclosure policy.
- Security advisory history.

## 13. Security acceptance criteria

Before release:
- Review kernel code.
- Review IOCTL access control.
- Run static analysis.
- Run Driver Verifier in a controlled environment.
- Test malformed input.
- Test device removal.
- Test disconnect recovery.
- Audit dependencies.
- Verify signing.
- Verify uninstallation.

## 14. Security philosophy

Never weaken Windows security to achieve controller compatibility.

If a required feature cannot be implemented securely, document the limitation and investigate a safer alternative.
