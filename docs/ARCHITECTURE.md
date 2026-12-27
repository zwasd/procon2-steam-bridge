# ProCon2 Steam Bridge — Architecture

Everything of ours runs in user mode, without administrator rights. The only driver is `usbip-win2`, which is not ours.

```text
Switch 2 Pro Controller
        | Bluetooth LE
Bluetooth        finds and connects controllers, exchanges raw data
        |
Protocol         turns raw data into buttons, sticks, motion and battery, and rumble into raw data
        |
ControllerCore   the newest state of a controller
        |
Emulation        the same controller as a USB host sees it
        |
Sessions         one USB/IP server for each controller, on 127.0.0.1
        | usbip-win2
Windows USB, then Steam
```

## Folders

- `src/Tray`: the tray tool, `ProCon2SteamBridge.exe`. Only what the user sees and clicks.
- `src/Sessions`: finds, connects and remembers controllers, and serves each one through USB/IP. It knows nothing
  about the user interface.
- `src/Bluetooth`: discovery, GATT, connections, commands and sound output. The only part that talks to the controller.
- `src/Protocol`: reads and writes the controller's data. It needs no hardware, so tests cover it well.
- `src/ControllerCore`: the shared state between the threads that receive and send.
- `src/Emulation`: USB descriptors, reports and answers of the virtual controller.
- `src/Audio`: records the PC's sound and compresses it for the headphone jack.
- `src/Common`: what the programs and `Sessions` share.
- `tools`: two command line programs for testing, and the scripts `check.ps1` and `package.ps1`.
- `packaging`: the installer, and the README that comes with the program.
- `tests` and `fuzz`: unit tests, and tests with random input.

Libraries keep the prefix `Switch2` in CMake, such as `Switch2Sessions` for `src/Sessions`.
Every build puts the three programs in its `bin` folder, such as `build\release\bin`.

## Rules

- Keep Bluetooth, protocol, emulation and user interface apart, so that each can be tested alone.
- Bluetooth uses the asynchronous Windows APIs. Never block the thread that draws the panel.
- Data from outside is untrusted; see [CODING_STANDARDS.md](CODING_STANDARDS.md).
- The host never writes to the real controller. Only rumble and player lights are passed on.
- No driver of our own before a prototype shows that it can work, and no Bluetooth in the kernel at all.
