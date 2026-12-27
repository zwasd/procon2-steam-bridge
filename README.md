# ProCon2 Steam Bridge

An open-source Windows 11 tray tool that connects a Nintendo Switch 2 Pro Controller over Bluetooth and shows it to
Steam as a wired one.

Not affiliated with Nintendo or Valve.

**An early version.** Buttons, sticks, motion, rumble, battery level and headphone sound work with one real controller.
Not tried yet: several controllers at once, long sessions and pairing. The files are not signed, so Windows will
probably warn you when you start them.

## Install

You need Windows 11 (x64), Bluetooth, and `usbip-win2`.

### 1. usbip-win2

This separate driver adds the virtual USB controller. It is not included, because you should decide about it yourself:

- It can crash Windows. Save your work first, and create a restore point.
- PCs that start Windows from a USB disk may no longer start.
- Any program on the PC can use it to add USB devices.

Install version [0.9.8.1](https://github.com/vadimgrn/usbip-win2/releases/tag/v.0.9.8.1), the one we tested, and restart
Windows. Leave Secure Boot and Memory Integrity on. [STEAM_TEST_PLAN.md](docs/STEAM_TEST_PLAN.md) has our review of it, the
file's hash and a command that installs only the parts you need.

### 2. ProCon2 Steam Bridge

Choose one from the [releases](../../releases):

- **`-setup.exe`** installs it for all users, with a Start menu entry. It needs administrator rights once.
- **`-portable.zip`** needs no installation. Unpack it anywhere and start `ProCon2SteamBridge.exe`.

To check a download, compare `Get-FileHash <file>` in PowerShell with `SHA256SUMS.txt`.

### Remove

- Installed: Windows Settings, Apps, Installed apps. It asks whether to delete your saved controllers as well.
- Zip file: turn off Start with Windows, quit the program and delete its folder. Saved controllers are in
  `%LOCALAPPDATA%\ProCon2SteamBridge`.
- `usbip-win2` has its own entry under Installed apps. Restart Windows afterwards.

## Use

1. Start the program. A small panel opens next to the clock, with your controllers and below them new ones that it finds.
2. Hold the controller's sync button until the lights sweep.
3. Click your controller. A new one shows its Bluetooth address. Once it is connected, it appears in Steam.
4. To stop playing, click the controller and disconnect it, or right-click the icon and quit.

The program remembers controllers. Next time, click one and then hold its sync button.

**The icon** is grey when nothing is connected, amber while waiting, green when connected, and red for a low battery or a
problem. Point at it for details. Windows may hide it behind the small arrow next to the clock; drag it out to keep
it in view. Click it for the panel, or right-click it for a menu with the same choices, except for names.

**The panel** searches when it opens, and a line moves at the top while it does. The button at the top right stops or
starts the search; stopping also ends the wait for a controller. The arrow keys, Enter and Esc work too. Settings has
names, deleting, every address, and Start with Windows, which is off at first.

**The battery level** is next to each connected controller, in steps of about 11%. At 11% or less Windows shows a
notification, though it may hide that during full-screen games.

**Sound:** to hear this PC's sound through wired headphones in the controller, click the controller and turn its sound
on. It arrives about 0.2 s late. The PC keeps playing it too, but you can mute the PC.

**Close it when you are not playing.** The Bluetooth link is not encrypted; [SECURITY.md](docs/SECURITY.md) says what that
means.

## Documentation

- [BUILD_GUIDE.md](docs/BUILD_GUIDE.md): building, checking and releasing.
- [ARCHITECTURE.md](docs/ARCHITECTURE.md): how the parts fit together.
- [ROADMAP.md](docs/ROADMAP.md): what works, what is not tried, and what may come.
- [SECURITY.md](docs/SECURITY.md): known risks and our rules.
- [CODING_STANDARDS.md](docs/CODING_STANDARDS.md) and [DEPENDENCIES.md](docs/DEPENDENCIES.md).
- [BLUETOOTH_PROTOCOL.md](docs/BLUETOOTH_PROTOCOL.md), [STEAM_TEST_PLAN.md](docs/STEAM_TEST_PLAN.md) and
  [TECHNICAL_DECISIONS.md](docs/TECHNICAL_DECISIONS.md): what we found out, tested and decided.

## Credits

- [ndeadly/switch2_controller_research](https://github.com/ndeadly/switch2_controller_research): the protocol.
- [SDL](https://github.com/libsdl-org/SDL) (zlib licence): how a host uses the controller. Our vibration and motion
  packets are adapted from its code.
- [Pad2Link](https://github.com/Akkeoss/Pad2Link) (MIT licence): pairing, report rate, headphone sound, and how to
  use `usbip-win2`. Our sound packets and attach command are adapted from its code.
- [switch2-pico](https://github.com/joshbirnholz/switch2-pico): headphone sound over Bluetooth.
- [Opus](https://opus-codec.org/) (BSD licence): compresses the sound.
- [Inno Setup](https://jrsoftware.org/) builds the installer.

## Licence

[MIT](LICENSE). The programs also contain Opus and code adapted from SDL and Pad2Link, which have their
own licences: see [THIRD_PARTY_NOTICES.txt](THIRD_PARTY_NOTICES.txt).
