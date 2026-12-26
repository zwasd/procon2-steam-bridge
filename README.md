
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
3. Select your controller with the up and down arrow keys and press Enter. A moving
   mark means that it is waiting or connecting, and a green dot that it is connected. It then appears in Steam.
4. To add another controller, press S to search again, then repeat steps 2 and 3. The search stops once a controller
   is connected. Several at once are not tested yet.
5. Press Q when you stop playing.

The program remembers controllers that were connected. Next time, select one and press Enter, then hold the sync button.
The page shows information about the selected controller, such as the input delay. Press D to delete it from the list;
the program asks first.

The battery level is next to each connected controller, in steps of about 11%. At 11% or less it turns red, and Windows
shows a notification. Windows may hide notifications during full-screen games.

To hear this PC's sound through wired headphones in the controller, select it and press H. This is off at first,
and quiet: press + for louder and - for quieter. The program remembers both for each controller. The sound arrives about 0.2 s late. The PC keeps playing it too, but you can mute the PC.

### From an icon next to the clock

Start `Switch2Tray.exe` instead. A small panel opens next to the clock with your controllers, and below them new ones
that it finds. One without a name shows its Bluetooth address. Click one to connect it. Click a connected one, which
also shows its battery, for its information, sound and volume, or to disconnect it. To name or delete your controllers,
use the buttons next to them under Settings, which also shows every address and has Start with Windows. No two controllers
can have the same name.

The panel searches when it opens, and a line moves at the top while it does. The button at the top right stops the
search, which also stops waiting for a controller, or starts it again. The panel closes when you click somewhere else,
and opens again when you click the icon. Right-click the icon for the same as a menu, except for names. The panel also works with the arrow keys, Enter and Esc. New icons may be
behind the small arrow next to the clock; drag it out to keep it in view. The icon is grey when nothing is
connected, amber while waiting, green when connected, and red for a low battery or a problem. Point at it for details.

The only notification is for a low battery. To start it whenever you sign in, turn on Start with Windows under Settings;
it is off at first. It then waits quietly, and searches for controllers only while the panel is open or you are connecting
one. Turn it off again before you move or delete the program.

It needs no administrator rights. Only one of the two programs can run at a time.
Information about the delay is only in the text menu.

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
