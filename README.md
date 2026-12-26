
# Switch2Windows

An open-source Windows 11 project for wireless Nintendo Switch 2 Pro Controller support and Steam integration.

## Project status

Not ready for use. What exists today are three programs:

- `Switch2BluetoothDiagnostic` finds, inspects, records and pairs a controller.
- `Switch2Tray` does the same as the menu of the next one, from an icon next to the clock.
- `Switch2VirtualController` presents a wireless controller as a wired one through USB/IP. Buttons, sticks,
  motion and rumble from a real controller work in Steam. This needs `usbip-win2`, a third-party driver.

Not tried yet: pairing, automatic reconnection and long sessions. There is no GUI, installer or driver of our
own. See [STEAM_TEST_PLAN.md](docs/STEAM_TEST_PLAN.md).

## Using it

Install `usbip-win2` first; its risks and the steps are in [STEAM_TEST_PLAN.md](docs/STEAM_TEST_PLAN.md). Then:

1. Build the project and start `Switch2VirtualController.exe`, without options.
2. Hold the controller's sync button until the lights sweep.
3. Press the number next to your controller, or mark it with the up and down arrow keys and press Enter. A moving
   mark means that it is waiting or connecting, and a green dot that it is connected. It then appears in Steam.
4. To add another controller, press S to search again, then repeat steps 2 and 3. The search stops once a controller
   is connected. Several at once are not tested yet.
5. Press Q when you stop playing.

The program remembers controllers that were connected. Next time, press the number, then hold the sync button. Press I
for information such as the input delay, and D to delete a controller from the list.

The battery level is next to each connected controller, in steps of about 11%. At 11% or less it turns red, and Windows
shows a notification. Windows may hide notifications during full-screen games.

To hear this PC's sound through wired headphones in the controller, press H and then its number. This is off at first,
and quiet: press + for louder and - for quieter. The program remembers the volume, and which controllers
had sound on. The sound arrives about 0.2 s late. The PC keeps playing it too, but you can mute the PC.

### From an icon next to the clock

Start `Switch2Tray.exe` instead, without a window. Click its icon to connect a controller, play sound, or quit. New icons
may be behind the small arrow next to the clock; drag it out to keep it in view. The icon is grey when nothing is
connected, amber while waiting, green when connected, and red for a low battery or a problem. Point at it for details.

It needs no administrator rights and does not start with Windows. Only one of the two programs can run at a time.
Delay and firmware information are only in the text menu.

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
- [SDL](https://github.com/libsdl-org/SDL): how a host uses the controller.
- [Pad2Link](https://github.com/Akkeoss/Pad2Link) (MIT licence): pairing, report rate, headphone sound, and how to
  use `usbip-win2`. We used its findings, not its code.
- [Opus](https://opus-codec.org/) (BSD licence): compresses the sound. See [DEPENDENCIES.md](docs/DEPENDENCIES.md).

## Disclaimer

This is an independent community project. It is not affiliated with or endorsed by Nintendo or Valve.

All compatibility claims are subject to hardware testing.

## License

To be determined. Apache-2.0 is the current candidate.
