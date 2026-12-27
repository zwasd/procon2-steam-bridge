
# ProCon2 Steam Bridge

An open-source Windows 11 tray tool that connects a Nintendo Switch 2 Pro Controller over Bluetooth and shows it to
Steam as a wired one.

Not affiliated with Nintendo or Valve.

## Project status

Not ready for use. What exists today are three programs:

- `Switch2BluetoothDiagnostic` finds, inspects, records and pairs a controller.
- `ProCon2SteamBridge` presents wireless controllers as wired ones through USB/IP, from an icon next to the clock.
  Buttons, sticks, motion and rumble from a real controller work in Steam. This needs `usbip-win2`, a third-party driver.
- `Switch2VirtualController` does the same for one controller from the command line, for testing.

Not tried yet: pairing, automatic reconnection and long sessions. There is no installer or driver of our own.
See [STEAM_TEST_PLAN.md](docs/STEAM_TEST_PLAN.md).

## Using it

Install `usbip-win2` first; its risks and the steps are in [STEAM_TEST_PLAN.md](docs/STEAM_TEST_PLAN.md). Then:

1. Build the project and start `build\release\bin\ProCon2SteamBridge.exe`. A small panel opens next to
   the clock, with your controllers and below them new ones that it finds.
2. Hold the controller's sync button until the lights sweep.
3. Click your controller. A new one shows its Bluetooth address. Once it is connected, it appears in Steam.
4. To add another controller, repeat steps 2 and 3. Several at once are not tested yet.
5. To stop playing, click the controller and disconnect it, or right-click the icon and quit.

The program remembers controllers that were connected. Next time, click one and then hold its sync button.

Click a connected controller for its information, sound and volume, or to disconnect it. To name or delete your
controllers, use the buttons next to them under Settings, which also shows every address and has Start with Windows. No
two controllers can have the same name.

The panel searches when it opens, and a line moves at the top while it does. The button at the top right stops the
search, which also stops waiting for a controller, or starts it again. The panel closes when you click somewhere else,
and opens again when you click the icon. Right-click the icon for the same as a menu, except for names. The panel also
works with the arrow keys, Enter and Esc.

New icons may be behind the small arrow next to the clock; drag it out to keep it in view. The icon is grey when nothing
is connected, amber while waiting, green when connected, and red for a low battery or a problem. Point at it for details.

The battery level is next to each connected controller, in steps of about 11%. At 11% or less Windows shows a
notification, the only one there is. Windows may hide notifications during full-screen games.

To hear this PC's sound through wired headphones in the controller, turn its sound on. This is off at first, and quiet.
The program remembers sound and volume for each controller. The sound arrives about 0.2 s late. The PC keeps playing it
too, but you can mute the PC.

To start the program whenever you sign in, turn on Start with Windows under Settings; it is off at first. It then waits
quietly, and searches for controllers only while the panel is open or you are connecting one. Turn it off again before
you move or delete the program.

It needs no administrator rights, and only one copy runs at a time. For the report rate and the delay, close it and use
`Switch2VirtualController` with `--device` and the controller's address.

## Goals


- Wireless Bluetooth connectivity.
- Button and analog stick support.
- Motion sensors.
- HD Rumble.
- Battery reporting.
- Virtual USB device support.
- Steam Switch 2 controller recognition.
- Native Windows GUI.
- Secure installation and updates.

## Technology

- C++23
- WinUI 3
- Windows Bluetooth APIs
- KMDF
- UdeCx feasibility investigation
- Windows SDK
- Windows Driver Kit

## Documentation

See the `docs/` directory.

## Security

See [SECURITY.md](docs/SECURITY.md).

## Development

See [BUILD_GUIDE.md](docs/BUILD_GUIDE.md).

## Credits

- [ndeadly/switch2_controller_research](https://github.com/ndeadly/switch2_controller_research): the protocol.
- [SDL](https://github.com/libsdl-org/SDL) (zlib licence): how a host uses the controller. Our vibration and motion
  packets are adapted from its code.
- [Pad2Link](https://github.com/Akkeoss/Pad2Link) (MIT licence): pairing, report rate, headphone sound, and how to
  use `usbip-win2`. Our sound packets and attach command are adapted from its code.
- [switch2-pico](https://github.com/joshbirnholz/switch2-pico): headphone sound over Bluetooth.
- [Opus](https://opus-codec.org/) (BSD licence): compresses the sound. See [DEPENDENCIES.md](docs/DEPENDENCIES.md).

## Disclaimer

This is an independent community project. It is not affiliated with or endorsed by Nintendo or Valve.

All compatibility claims are subject to hardware testing.

## License

[MIT](LICENSE). The programs also contain Opus and code adapted from SDL and Pad2Link, which have their
own licences: see [THIRD_PARTY_NOTICES.txt](THIRD_PARTY_NOTICES.txt).
