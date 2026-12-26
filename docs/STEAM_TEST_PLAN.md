# Switch2Windows — Steam Test Plan

Goal: find out whether Steam accepts a virtual USB Switch 2 Pro Controller, before we write a driver.

**Passed on 2026-12-26** with `usbip-win2` 0.9.8.1; see step 3. Each step that installs something needs the
user's approval first.

## Decision

Changed on 2026-12-26. The user accepts installing `usbip-win2` 0.9.8.1 on the main PC, in the way that
Pad2Link does. It was installed that day and Windows restarted; both drivers load, and Secure Boot and Memory
Integrity are still on. The crash bug below is still there.

- Use only the official installer, unchanged, with the SHA-256 recorded below.
- Install only the drivers and the command line program.
- Attach in low-latency mode. It may avoid the crash (issue #209), but nobody has confirmed that.
- First save all work and create a restore point. Secure Boot and Memory Integrity stay on.
- Move to the next release once it fixes issues #203 and #209, after reviewing it the same way.
- A virtual machine is safer but takes much more setup. It becomes necessary only for test versions of our
  own driver, which would not have Microsoft's signature.

### Installing

Run from the folder that holds the downloaded file. It installs only if the hash matches.

```powershell
$file = '.\USBip-0.9.8.1-x64.exe'
if ((Get-FileHash $file).Hash -ne '38cad6d4432b52d5bb9409d9ad03b72fdffc4ada4cd3a48fbeca1a2752a8518a') { throw 'Wrong file' }
& $file /SILENT /SUPPRESSMSGBOXES /NORESTART /SP- /NOICONS /COMPONENTS="main,client"
```

Restart Windows afterwards. Then this attaches the virtual controller once the real one has connected. If the
real one is away for 30 seconds, it removes the virtual one until the real one is back:

```powershell
.\build\release\tools\Switch2VirtualController\Switch2VirtualController.exe --device 5A --attach
```

## What Steam needs

From SDL's Switch 2 driver (`SDL_hidapi_switch2.c`, read 2026-12-25). Steam uses SDL, but its own build may
differ, so treat this as likely rather than proven.

- USB only. The Bluetooth path returns "not supported".
- Vendor `0x057E`, product `0x2069`.
- Interface 0: HID, for input reports. Interface 1: vendor-specific, with one bulk endpoint each way.
- Commands arrive on interface 1, and SDL reads a reply to each. They cover:
  - flash reads: serial number (`0x13000`), motion calibration (`0x13040`, `0x13100`), stick calibration
    (`0x13080`, `0x130C0`), user stick calibration (`0x1FC040`, `0x1FC080`)
  - feature selection, rumble setup and player lights
  - choosing report `0x09`, then starting input

SDL fails if a command cannot be sent. It only logs a warning if a flash read fails.

The published USB descriptors also list three audio interfaces (2 to 4). We plan to leave them out at
first. Unknown: whether Steam minds.

Observed (2026-12-25) with a real controller connected by USB:

- It works in Steam. Unknown: which name Steam showed, and whether motion was checked.
- Interface 0 uses `HidUsb`, interface 1 uses `WinUSB` and interface 2 uses `usbaudio`. All are part of
  Windows.
- Interface 1 has the compatible ID `USB\MS_COMP_WINUSB`, so the controller itself asks for WinUSB. Our
  virtual controller must do the same.
- The device revision is `0201`; the published descriptors come from a different one.

Unknown:

- The real controller's descriptors that ask for WinUSB. Ours follow Microsoft's specification, and use the
  request code and interface ID that Windows recorded for the real one.
- Whether our motion data in report `0x09` is right. It follows how SDL reads it; a few fields are unknown.
- How a real controller answers a command it does not know. Ours acknowledges it, as Pad2Link does, and
  prints it. It stays silent if the command would change memory, firmware or pairing.
- The real reply to command `01`/`01`, which SDL sends. Ours only acknowledges it.

## Steps

1. **Baseline, no installation.** Done: Steam accepts the real controller over USB. Still to record: its
   full descriptors.
2. **Virtual controller, no driver.** Built: `Switch2VirtualController` listens only on `127.0.0.1`, and
   uses made-up calibration and serial values. Unit tests and a local test client pass.
   Not included: audio.
   With `--device 5A` it passes on a real controller's input over Bluetooth. Tested on 2026-12-26: all 21
   buttons and both sticks arrived. Stick positions are scaled with the controller's own calibration, and
   rest within about 2% of the virtual centre.
   Motion arrived too, decoded the way SDL does it: turns on all three axes had the right direction, and
   gravity confirmed the two tilts. At rest it drifted less than 0.1 degrees per second.
   Rumble in SDL's form reached both motors and stopped on time. Unknown: whether Steam sends the same form.
   The program prints the first report it does not recognise.
   With `--native-input` it forwards the controller's own report `0x09` instead, with its real calibration and
   serial number. Tested on 2026-12-26: button A and both sticks worked, but most motion data came in a form
   that SDL ignores. So this is not the default, and Steam's motion test would probably fail with it.
   It accepts only a Pro Controller 2, and after connecting only that same one until a restart. This is not
   full protection: Bluetooth addresses can be faked, and the link is not paired.
3. **Steam test.** Install `usbip-win2` as described above, attach the virtual
   controller, and record what Steam shows. Use Steam's own controller test for the buttons, sticks, motion
   and rumble. Before calibrating anything in Steam, check whether it looks right without that.
   Done on 2026-12-26 in the default mode, over Bluetooth, in one session of about five minutes:
   - Windows loaded `usbccgp`, `HidUsb` and `WinUSB` without errors, and did not crash.
   - Steam opened it with its HIDAPI driver and chose report `0x09`.
   - The user confirmed all buttons, sticks, motion and rumble in Steam, without calibrating.
   - Steam calls it "Nintendo Switch Pro Controller", without the "2". Its log has the same name for the real
     controller over USB, so this is not a fault of ours.
   - Stopping the program removed the device cleanly.
   Later that day, with the real controller: the virtual one appeared only after the real one connected, stayed
   through a short loss, was removed after 30 seconds away and came back afterwards. Steam followed each time.
   Not tested: long sessions, games, sleep and pairing.
4. **Decide.** Only then plan our own UDE driver, or stop.

Pass: Steam names the controller as it names the real one over USB, and shows correct buttons, sticks and motion, and
its rumble test works.

## Writing our own driver

Possible, and it should be much smaller than `usbip-win2`, because it would support one known device on
one PC.

| | `usbip-win2` | Ours |
| --- | --- | --- |
| Devices | Any USB device | One fixed controller |
| Source of data | Network, from inside the kernel | Our service, through validated requests |
| USB hub filter | Yes, on every USB 3 hub | Probably not needed |
| Who can use it | Any program | Our service only |

- The filter exists because UDE does not pass on configuration and interface changes. Without the audio
  interfaces, our device has nothing to switch between. This is an assumption to test.
- It must still be a kernel driver, built on Microsoft's UdeCx. Mistakes can crash Windows.
- Building it needs the Windows Driver Kit. Version 10.0.28000.3231 is installed, but not tried yet.
- Development uses test signing in a virtual machine. The main PC keeps Secure Boot and Memory Integrity.
- A public release needs Microsoft's signature, which requires an EV certificate and a Partner Center
  account. `usbip-win2` is signed with help from the Open Source Codesigning Initiative (OSSign). Unknown:
  whether they would accept this project.

## Safety review of usbip-win2 0.9.8.1 (2026-12-25)

File: `USBip-0.9.8.1-x64.exe`
SHA-256: `38cad6d4432b52d5bb9409d9ad03b72fdffc4ada4cd3a48fbeca1a2752a8518a`

We unpacked the installer without running it. We searched the source for risky calls and read selected
parts. This is not a full audit, and we did not prove that the binaries were built from that source.

| Check | Result |
| --- | --- |
| Hash | Matches GitHub |
| Installer signature | Valid: Cloudyne Systems (Scheibling Consulting AB), EV certificate |
| Both drivers and their catalogs | Valid: Microsoft Windows Hardware Compatibility Publisher |
| `usbip.exe`, `wusbip.exe`, `devnode.exe` | Valid, same signer as the installer |
| `libusbip.dll`, `resources.dll` | Not signed |
| Microsoft Defender | No threats in the installer or the unpacked programs and drivers |
| VirusTotal | 2 of 69 engines on 2026-12-13, as reported in issue #214; not rechecked by us |
| Hybrid Analysis | 3 of 24 engines on 2026-09-27, as reported in issue #214 |
| Source search | No downloads, code injection, key logging, hidden processes or unexpected addresses found |

The VirusTotal labels were generic (`malicious_confidence_70%` and `Malicious`). That fits a false positive,
but no vendor has confirmed one.

### Risks

- **Crash:** 0.9.8.1 can crash Windows with `PFN_LIST_CORRUPT` (issue #209). The author confirmed it. The
  first report was on Windows build 26300 with Memory Integrity on, the same build as our PC.
- **Steam fault:** 0.9.8.x breaks a Steam Controller Puck that worked with 0.9.7.7 (issue #203). It is fixed
  in the source but not released.
- **Startup failure:** its filter driver is registered on every USB 3 root hub. PCs that start Windows from
  a USB disk have failed to boot (issue #201).
- **Open access:** any program on the PC can use the driver to attach devices and make network connections.
  The source describes this as a deliberate choice.
- **Test certificate:** the source includes a root certificate with a public private key. This release's
  installer does not contain or install it. Never install a build that does.

### Removal

Uninstall from Windows Settings and restart. Then check that `pnputil /enum-drivers` lists no `usbip2_ude.inf`
or `usbip2_filter.inf`, and that the task "USBip Detach All On Reboot Or Shutdown" is gone. In a virtual
machine, restore the snapshot instead.

## Sources

- <https://github.com/vadimgrn/usbip-win2/releases/tag/v.0.9.8.1>
- <https://github.com/vadimgrn/usbip-win2/issues/201>, `/203`, `/209`, `/214`
- <https://learn.microsoft.com/en-us/windows-hardware/drivers/usbcon/writing-a-ude-client-driver>
- <https://learn.microsoft.com/en-us/windows-hardware/drivers/dashboard/code-signing-reqs>
- <https://github.com/libsdl-org/SDL/blob/main/src/joystick/hidapi/SDL_hidapi_switch2.c>
- <https://github.com/ndeadly/switch2_controller_research/blob/master/descriptors.md>
- <https://github.com/Akkeoss/Pad2Link>, version 1.1.0
