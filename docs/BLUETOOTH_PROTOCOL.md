# Switch2Windows — Bluetooth Protocol Notes

Each fact is marked:

- **Published**: documented by someone else, not yet confirmed by us.
- **Observed**: confirmed by us, with the date and conditions.
- **Unknown**: still to be investigated.

Main source: [ndeadly/switch2_controller_research](https://github.com/ndeadly/switch2_controller_research).
We use its facts, not its text or code, because we found no licence for it.

## Connection

- Published: the controller uses Bluetooth LE with its own GATT services, not HID over GATT.
- Published: it disconnects if the host starts standard Bluetooth pairing. Never call the Windows
  pairing API for it.
- Published: Nintendo's own pairing is optional for receiving input, and writes the host address and
  key to the controller's storage.
- Observed (2026-12-25): product ID `0x2069` and the standard and reconnection advertisements match the
  published format on a real Pro Controller 2.
- Observed (2026-12-25, one attempt): a controller sending reconnection advertisements did not answer
  a connection from Windows.
- Observed (2026-12-25): in pairing mode, a real Pro Controller 2 accepts a connection from Windows
  without pairing, and lists its services over a 15 ms link.
- Unknown: whether that pairing displaces an existing Switch 2 pairing. We do not perform it.
- Published: the controller needs that pairing to reconnect to a console automatically.
- Unknown: whether it can reconnect to Windows without it.
- Published: the console uses a 5 ms connection interval.
- Observed (2026-12-25, Windows 11 build 26300): the fastest preset Windows offers,
  `ThroughputOptimized`, requests exactly 15 ms.
- Observed (2026-12-25): input is not limited to one report per interval. Report 0x05 averaged 226 to
  301 per second while Windows gave the interval as 15 ms.
- Unknown: why the rate varies; it fell to about 100 per second in the last 35 s of one capture.

## Advertisement

Manufacturer data, company ID `0x0553`. Offsets exclude the company ID. All published.

- 3–4: vendor ID, little-endian, `0x057E`
- 5–6: product ID, little-endian
- 9: `0x81` when asking a console to wake, otherwise `0x00`
- 10–15: address of the host being sought, least significant byte first; zero if none

Product IDs: `0x2066` Joy-Con 2 (R), `0x2067` Joy-Con 2 (L), `0x2069` Pro Controller 2,
`0x2073` GameCube controller.

## Input

Service `ab7de9be-89fe-49ad-828f-118f09df7fd0`. All published.

- Report 0x05, every controller: `ab7de9be-89fe-49ad-828f-118f09df7fd2`
- Report 0x09, Pro Controller 2: `7492866c-ec3e-4619-8258-32755ffcc0f8`
- Observed (2026-12-25): a real Pro Controller 2 has this service and both characteristics, which offer
  read and notify.
- Published layout of report 0x05, little-endian: buttons at 4–7, left stick at 10–12, right stick at
  13–15 (two 12-bit values each), battery millivolts at 31–32, motion at 42–59. The button bits are in
  `input_report.h`.
- Observed (2026-12-25): on a real Pro Controller 2, all 21 buttons, including both stick clicks, match
  the published bits. On the left stick, higher X is right and higher Y is up.
- Observed (2026-12-25): the right stick's directions are the same as the left one's.
- Observed (2026-12-25): bytes 0–3 are a millisecond clock, not the published report counter. They
  matched the PC clock to within 0.1% in two captures.
- Reports match the USB ones, without the leading report ID.
- Observed (2026-12-25): report 0x05 is 63 bytes and starts without a setup command.
- Observed (2026-12-25): bytes 16 to 62 of report 0x05, except byte 31, never changed in two captures.
  Motion data stays off until requested.
- Observed (2026-12-25): the controller accepted the two commands listed below, and motion data was in
  every report after the first. Its clock counts microseconds.
- Observed (2026-12-25): with the controller flat, X points right, Y towards the USB-C edge and Z up. At
  rest the axis pointing up reads about +1 g. Rotation follows the right-hand rule. Quarter turns match
  the published scales (8 g and 2000 degrees per second at 32767), but only roughly.
- Observed (2026-12-25): at rest, rotation read up to 1.2 degrees per second, so it needs calibration.
- Observed (2026-12-25, one capture): report 0x05 averaged 121 per second with motion on, against 226 to
  301 with it off. Unknown: whether motion is the cause.
- Unknown: the temperature scale. The raw value stayed near 1.
- Unknown: whether report 0x09 starts without a setup command.
- The packed motion format in report 0x09 is known only from how SDL reads it. We have not checked it
  against a real controller, and a few fields are unknown.

## Rumble

Pro Controller 2 only: write without response to `cc483f51-9258-427d-a939-630c31f72b05`.

- Published: 42 bytes. Byte 0 is `00`, the left motor is at 1-16, the right one at 17-32, and the rest is
  unused. The USB report is the same with `02` first.
- From SDL's driver: each motor starts with `50` plus a counter from 0 to 15, then five bytes that pack a
  high and a low frequency with their amplitudes. SDL limits the amplitude to 29000.
- Unknown: the other ten bytes of each motor, which SDL leaves at zero. We refuse reports that use them,
  and print the first one.
- Observed (2026-12-26): both motors followed these reports, with no command to turn rumble on. We tried
  10% of SDL's limit, on both motors together.
- Observed (2026-12-26): the motion sensor saw the vibration start and end within about 0.1 s of the
  request. When the host stopped sending without a stop report, it ended about 0.25 s later, as intended.
- Observed (2026-12-26, one test): during the second of two buzzes, about half as many motion samples
  arrived. Unknown: whether rumble slows input in longer use.

## Hardware test

Do not pair the controller in Windows Settings. Close other controller bridge apps, and turn Bluetooth
on. Start `inspect` or `capture` first, then hold the sync button until the lights sweep.
If several controllers are listed, add `--device` and the last two characters of the address.

```powershell
$tool = '.\build\release\tools\Switch2BluetoothDiagnostic\Switch2BluetoothDiagnostic.exe'
& $tool scan
& $tool inspect
& $tool capture --seconds 60
```

The tool writes one thing to the controller: the standard setting that turns notifications on or
off for the chosen report. It sends no controller commands unless `capture --motion` is used, and no
rumble unless `rumble` is used. `capture --motion` turns on the reply channel (`c765a961-…`) and sends two to the command channel (`649d4ac9-…`):

- `0c 91 01 02 00 04 00 00 07 00 00 00`: allow buttons, sticks and motion
- `0c 91 01 04 00 04 00 00 07 00 00 00`: turn those on

The format is published. Unknown: whether the setting outlasts the connection.

When it uses a real controller, `Switch2VirtualController` sends five commands: the two above, and three
that only read the controller's memory:

- `02 91 01 01 00 08 00 00 00 00 00 00 80 30 01 00`: left stick calibration
- `02 91 01 01 00 08 00 00 00 00 00 00 c0 30 01 00`: right stick calibration
- `02 91 01 01 00 08 00 00 00 00 00 00 40 30 01 00`: motion sensor offset

Observed (2026-12-26): the controller answered both stick reads with believable values. After scaling with
them, the sticks rested within 33 of the virtual centre, 2048, compared with about 90 before. We do not
read the calibration that a user can make on the console, which is stored elsewhere.

Observed (2026-12-26): the stored motion offset was -0.40, -0.07 and 0.15 degrees per second, but at rest
the sensor then read about -1.3, -0.9 and 0.2. A day earlier it read 0.1, -1.2 and 0.3. The offset changes
between sessions, so we also measure it whenever the controller lies still. That cut the drift
from about 0.9 to less than 0.1 degrees per second.

`capture` keeps the PC awake while it runs. It fails if the link drops, reports stop arriving or the
PC cannot keep up. Stopping with Ctrl+C is not a failure; the output says how the capture ended.

Observed (2026-12-25): captures of 20 s and 124.5 s, the second stopped by hand, had no disconnects,
dropped reports or gaps of 50 ms or more.

Unknown: whether the link stays up for longer sessions. Test this once the service can run in the
background.

Record here: date, Windows build, Bluetooth adapter and driver, controller firmware if known,
report rate, connection interval, and any disconnects.
