# ProCon2 Steam Bridge — Roadmap

## Works, tried with one real controller

- Buttons, sticks, motion and rumble in Steam, through `usbip-win2`.
- Connecting with the sync button, and again after a loss.
- The tray icon and its panel: saved and new controllers, names, a search that can be stopped, Start with Windows.
- Battery level and firmware information.
- The PC's sound through the headphone jack, remembered for each controller.

## Written, but not tried

- Several controllers at once.
- The low battery warning with a battery that is really low.
- Pairing, only in `Switch2BluetoothDiagnostic`. It would allow reconnecting with any button, but it replaces the
  console's pairing. The risks are in [SECURITY.md](SECURITY.md).

Also not tested: long sessions, and sleep of the PC or the controller.

## May come later

- An installer with an uninstaller. A first version is written but not tested, so releases are zip files for now.
- Signed programs.
- Other controllers, such as Joy-Con 2 and the GameCube one. We have none to test with.
- Our own driver instead of `usbip-win2`. [STEAM_TEST_PLAN.md](STEAM_TEST_PLAN.md) says what it would take. It needs a
  working prototype and a signature from Microsoft first.
- A larger window with live input, motion graphs and diagnostics (WinUI 3), and a background service. Neither is
  needed for playing.

## Before version 1.0

- Long sessions, sleep and several controllers work.
- The programs and any driver of our own are signed.
- People can report security problems privately on GitHub.

Do not call a feature supported before it was tried with real hardware.
